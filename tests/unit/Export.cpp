#include "export/Wave.h"
#include <memory>
#include "midi/SequenceFile.h"
#include <doctest/doctest.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <limits>
#include <bit>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <random>
#include <string>
#include <thread>
#include <vector>

using namespace fb;
namespace fs = std::filesystem;
namespace {
struct Folder {
    fs::path dir = fs::temp_directory_path() / ("natterjack-export-" + std::to_string(std::random_device{}()));
    Folder() { REQUIRE(fs::create_directory(dir)); }
    ~Folder() {
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
};

std::string bytes(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

uint32_t little(const std::string& data, size_t offset, int width = 4) {
    uint32_t v = 0;
    for (int i = 0; i < width; ++i)
        v |= uint32_t(uint8_t(data.at(offset + i))) << (8 * i);
    return v;
}

struct WavInfo {
    uint32_t riffSize = 0, format = 0, channels = 0, rate = 0, bits = 0;
    uint32_t dataSize = 0, factFrames = 0;
    bool hasFact = false;
    size_t dataOffset = 0;
    uint32_t frames() const {
        return dataSize / (bits / 8 * channels);
    }
};

WavInfo parseWav(const std::string& data) {
    WavInfo info;
    REQUIRE(data.size() >= 12);
    CHECK(data.substr(0, 4) == "RIFF");
    CHECK(data.substr(8, 4) == "WAVE");
    info.riffSize = little(data, 4);
    size_t at = 12;
    while (at + 8 <= data.size()) {
        const auto id = data.substr(at, 4);
        const uint32_t size = little(data, at + 4);
        if (id == "fmt ") {
            info.format = little(data, at + 8, 2);
            info.channels = little(data, at + 10, 2);
            info.rate = little(data, at + 12);
            info.bits = little(data, at + 22, 2);
        } else if (id == "fact") {
            info.hasFact = true;
            info.factFrames = little(data, at + 8);
        } else if (id == "data") {
            info.dataOffset = at + 8;
            info.dataSize = size;
            break;
        }
        at += 8 + size + (size & 1);
    }
    REQUIRE(info.dataOffset > 0);
    CHECK(info.riffSize == data.size() - 8);
    CHECK(info.dataOffset + info.dataSize == data.size());
    return info;
}

std::vector<float> floatSamples(const fs::path& path, WavInfo* out = nullptr) {
    const auto data = bytes(path);
    const auto info = parseWav(data);
    REQUIRE(info.format == 3);
    REQUIRE(info.bits == 32);
    REQUIRE(info.channels == 2);
    if (out) *out = info;
    std::vector<float> result(info.frames() * 2);
    for (size_t i = 0; i < result.size(); ++i)
        result[i] = std::bit_cast<float>(little(data, info.dataOffset + i * 4));
    return result;
}

int musicalFrames(const Project& p, int bars, int rate) {
    const int steps = p.song.enabled ? p.song.steps() : 16 * bars;
    return int(waveFrames(steps, p.swing, p.tempo, rate));
}

struct MidiInfo {
    int notes = 0;
    std::uint64_t endTick = 0;
};

std::vector<MidiInfo> parseMidi(const std::string& data) {
    auto read16 = [](const std::string& bytes, size_t at) {
        return (uint32_t(uint8_t(bytes.at(at))) << 8) | uint32_t(uint8_t(bytes.at(at + 1)));
    };
    auto read32 = [](const std::string& bytes, size_t at) {
        return (uint32_t(uint8_t(bytes.at(at))) << 24) | (uint32_t(uint8_t(bytes.at(at + 1))) << 16)
             | (uint32_t(uint8_t(bytes.at(at + 2))) << 8) | uint32_t(uint8_t(bytes.at(at + 3)));
    };
    REQUIRE(data.size() >= 14);
    CHECK(data.substr(0, 4) == "MThd");
    CHECK(read32(data, 4) == 6);
    CHECK(read16(data, 8) == 1);
    const int count = read16(data, 10);
    CHECK(read16(data, 12) == 9600);
    std::vector<MidiInfo> result;
    size_t at = 14;
    for (int t = 0; t < count; ++t) {
        REQUIRE(at + 8 <= data.size());
        CHECK(data.substr(at, 4) == "MTrk");
        const size_t length = read32(data, at + 4);
        at += 8;
        REQUIRE(at + length <= data.size());
        const size_t end = at + length;
        MidiInfo info;
        std::uint64_t tick = 0;
        auto vlq = [&]() {
            uint32_t value = 0;
            for (int i = 0; i < 4; ++i) {
                REQUIRE(at < end);
                const auto byte = uint8_t(data[at++]);
                value = (value << 7) | (byte & 127u);
                if (byte < 128) break;
            }
            return value;
        };
        while (at < end) {
            tick += vlq();
            REQUIRE(at < end);
            const auto status = uint8_t(data[at++]);
            if (status == 0xff) {
                REQUIRE(at < end);
                const auto type = uint8_t(data[at++]);
                const auto size = vlq();
                REQUIRE(at + size <= end);
                at += size;
                if (type == 0x2f) break;
            } else {
                const int kind = status & 0xf0;
                REQUIRE((kind == 0x80 || kind == 0x90));
                REQUIRE(at + 2 <= end);
                const auto velocity = uint8_t(data[at + 1]);
                at += 2;
                if (kind == 0x90 && velocity) ++info.notes;
            }
        }
        info.endTick = tick;
        result.push_back(info);
        at = end;
    }
    CHECK(at == data.size());
    return result;
}

void clearProject(Project& p) {
    p.tempo = 120;
    p.swing = 50;
    p.master = -12;
    p.mute = false;
    p.effects = fx::Settings{};
    p.song = Song{};
    p.song.enabled = false;
    for (auto& track : p.tracks) {
        track.gain = 0;
        track.pan = 0;
        track.mute = false;
        track.solo = false;
        track.selected = 0;
        track.resolution = 0;
        for (auto& bank : track.banks) {
            bank.length = 16;
            for (auto& lane : bank.lanes) lane = {};
        }
    }
}

void setNote(Project& p, int track, int stepIndex, int note, int gate = 60) {
    Step s;
    s.note = note;
    s.velocity = 120;
    s.gate = gate;
    s.enabled = true;
    p.tracks[track].banks[0].lanes[0][stepIndex] = s;
}

Project singleNoteProject(int gate = 60) {
    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    auto p = Project::capture(engine);
    clearProject(p);
    setNote(p, 0, 0, 48, gate);
    return p;
}

Project mixedProject() {
    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    auto p = Project::capture(engine);
    p.tempo = 150;
    p.swing = 58;
    p.effects.values[fx::delay] = 34;
    p.effects.values[fx::feedback] = 52;
    p.effects.values[fx::reverb] = 38;
    p.effects.values[fx::drive] = 22;
    p.effects.lanes[fx::delay][4] = 60;
    p.effects.lanes[fx::reverb][9] = 70;
    return p;
}
}

TEST_CASE("the integer quantizer clamps to symmetric full scale at 16 and 24 bits") {
    CHECK(quantizeSample(0.f, 16) == 0);
    CHECK(quantizeSample(1.f, 16) == 32767);
    CHECK(quantizeSample(-1.f, 16) == -32767);
    CHECK(quantizeSample(1.f, 24) == 8388607);
    CHECK(quantizeSample(-1.f, 24) == -8388607);
    for (float huge : {1.5f, 10.f, 1e6f, 1e30f}) {
        CHECK(quantizeSample(huge, 16) == 32767);
        CHECK(quantizeSample(huge, 24) == 8388607);
        CHECK(quantizeSample(-huge, 16) == -32767);
        CHECK(quantizeSample(-huge, 24) == -8388607);
    }
    CHECK(quantizeSample(std::numeric_limits<float>::infinity(), 16) == 32767);
    CHECK(quantizeSample(-std::numeric_limits<float>::infinity(), 24) == -8388607);
    CHECK(quantizeSample(std::numeric_limits<float>::quiet_NaN(), 16) == 0);
    TpdfDither noise;
    for (int i = 0; i < 1000; ++i) {
        const float d = noise.next() / 32767.f;
        CHECK(quantizeSample(4.f + d, 16) == 32767);
        CHECK(quantizeSample(-4.f + d, 16) == -32767);
        CHECK(quantizeSample(4.f, 24) == 8388607);
        CHECK(quantizeSample(-4.f, 24) == -8388607);
    }
}

TEST_CASE("TPDF dither is unbiased with quarter-LSB error variance around every code") {
    constexpr int count = 1000000;
    TpdfDither noise;
    double sum = 0, square = 0;
    for (int i = 0; i < count; ++i) {
        const int q = quantizeSample(noise.next() / 32767.f, 16);
        sum += q;
        square += double(q) * q;
    }
    // sigma = 0.5 LSB gives standard error 0.0005 LSB for the mean.
    CHECK(std::abs(sum / count) < 0.01);
    CHECK(std::abs(square / count - 0.25) < 0.03);

    constexpr int samples = 200000;
    for (double fraction : {0.1, 0.25, 0.4, 0.6, 0.9}) {
        const double target = 1000.0 + fraction;
        const float input = float(target / 32767.0);
        CHECK(quantizeSample(input, 16) == (fraction < 0.5 ? 1000 : 1001));
        noise.reset();
        double error = 0, errorSquare = 0, output = 0;
        for (int i = 0; i < samples; ++i) {
            const int q = quantizeSample(input + noise.next() / 32767.f, 16);
            const double e = double(q) - target;
            error += e;
            errorSquare += e * e;
            output += q;
        }
        // Standard errors: 0.0011 LSB for the mean and 0.002 LSB for the variance.
        CHECK(std::abs(error / samples) < 0.015);
        CHECK(std::abs(errorSquare / samples - 0.25) < 0.04);
        CHECK(std::abs(output / samples - target) < 0.015);
        if (fraction == 0.25) CHECK(output / samples > target - 0.015);
    }
}

TEST_CASE("dithered 16-bit exports repeat byte for byte and 24-bit and float ignore dither") {
    Folder folder;
    const auto project = mixedProject();
    const auto a = folder.dir / "a.wav";
    const auto b = folder.dir / "b.wav";
    Wave plain{48000, 16, 1};
    Wave dithered{48000, 16, 1};
    dithered.dither = true;
    REQUIRE(plain.render(project, a));
    REQUIRE(dithered.render(project, b));
    const auto reference = bytes(a);
    const auto first = bytes(b);
    CHECK(first != reference);
    REQUIRE(dithered.render(project, b));
    CHECK(bytes(b) == first);
    for (int depth : {24, 32}) {
        Wave normal{48000, depth, 1};
        Wave withDither{48000, depth, 1};
        withDither.dither = true;
        REQUIRE(normal.render(project, folder.dir / "normal.wav"));
        REQUIRE(withDither.render(project, folder.dir / "dither.wav"));
        CHECK(bytes(folder.dir / "normal.wav") == bytes(folder.dir / "dither.wav"));
    }
    auto muted = project;
    muted.mute = true;
    REQUIRE(plain.render(muted, a));
    REQUIRE(dithered.render(muted, b));
    const auto quietPlain = bytes(a);
    const auto quietDither = bytes(b);
    CHECK_NE(quietPlain, quietDither);
    const auto info = parseWav(quietPlain);
    const auto infoDither = parseWav(quietDither);
    CHECK(info.frames() == infoDither.frames());
    size_t nonzero = 0;
    for (uint32_t i = 0; i < infoDither.frames(); ++i) {
        for (int side = 0; side < 2; ++side) {
            const int16_t sample = int16_t(little(quietDither, infoDither.dataOffset + size_t(i) * 4 + side * 2, 2));
            CHECK(std::abs(int(sample)) <= 1);
            if (sample) ++nonzero;
        }
    }
    CHECK(nonzero > infoDither.frames() / 3);
}

TEST_CASE("tail exports extend every rate with the exact header and zero last frame") {
    Folder folder;
    const auto project = mixedProject();
    for (int hz : {44100, 48000, 96000}) {
        Wave plain{hz, 24, 1};
        Wave extended{hz, 24, 1};
        extended.tail = true;
        const auto dryPath = folder.dir / ("plain-" + std::to_string(hz) + ".wav");
        const auto tailPath = folder.dir / ("tail-" + std::to_string(hz) + ".wav");
        REQUIRE(plain.render(project, dryPath));
        REQUIRE(extended.render(project, tailPath));
        const auto dry = bytes(dryPath);
        const auto wet = bytes(tailPath);
        const auto dryInfo = parseWav(dry);
        const auto wetInfo = parseWav(wet);
        const uint32_t frames = uint32_t(musicalFrames(project, 1, hz));
        const int fade = (hz + 100) / 200;
        CHECK(dryInfo.frames() == frames);
        CHECK(wetInfo.frames() > frames);
        CHECK(wetInfo.frames() <= frames + uint32_t(30 * hz));
        CHECK(wetInfo.bits == 24);
        CHECK(wetInfo.rate == uint32_t(hz));
        CHECK(wetInfo.dataSize == wetInfo.frames() * 6);
        CHECK(wetInfo.riffSize == wet.size() - 8);
        const size_t prefix = size_t(frames - fade) * 6;
        CHECK(wet.substr(wetInfo.dataOffset, prefix) == dry.substr(dryInfo.dataOffset, prefix));
        const size_t lastFrame = wetInfo.dataOffset + size_t(wetInfo.frames() - 1) * 6;
        for (int i = 0; i < 6; ++i) CHECK(wet[lastFrame + i] == 0);
    }
}

TEST_CASE("pattern and song tails never restart the sequence") {
    Folder folder;
    for (bool songMode : {false, true}) {
        auto project = singleNoteProject();
        if (songMode) {
            project.song.enabled = true;
            project.song.length = 1;
            project.song.scenes[0] = Scene{};
            project.song.scenes[0].clips = {0, Scene::rest, Scene::rest, Scene::rest};
            project.song.scenes[0].bars = 1;
        }
        Wave plain{48000, 24, 1};
        Wave extended{48000, 24, 1};
        extended.tail = true;
        const auto dryPath = folder.dir / (songMode ? "song-plain.wav" : "pattern-plain.wav");
        const auto tailPath = folder.dir / (songMode ? "song-tail.wav" : "pattern-tail.wav");
        REQUIRE(plain.render(project, dryPath));
        REQUIRE(extended.render(project, tailPath));
        const auto dry = bytes(dryPath);
        const auto wet = bytes(tailPath);
        const auto dryInfo = parseWav(dry);
        const auto wetInfo = parseWav(wet);
        const uint32_t frames = uint32_t(musicalFrames(project, 1, 48000));
        const int fade = (48000 + 100) / 200;
        CHECK(dryInfo.frames() == frames);
        CHECK(wetInfo.frames() == frames + uint32_t(fade));
        const size_t prefix = size_t(frames - fade) * 6;
        CHECK(wet.substr(wetInfo.dataOffset, prefix) == dry.substr(dryInfo.dataOffset, prefix));
        for (size_t i = wetInfo.dataOffset + size_t(frames) * 6; i < wet.size(); ++i)
            CHECK(wet[i] == 0);
        CHECK(wetInfo.dataSize == wetInfo.frames() * 6);
        CHECK(wetInfo.riffSize == wet.size() - 8);
    }
}

TEST_CASE("delay repeats separated by gaps longer than 5 ms are kept in the tail") {
    Folder folder;
    auto project = singleNoteProject();
    project.effects.values[fx::delay] = 100;
    project.effects.values[fx::feedback] = 65;
    project.effects.division = 3;
    Wave plain{44100, 32, 1};
    Wave extended{44100, 32, 1};
    extended.tail = true;
    const auto dryPath = folder.dir / "delay-plain.wav";
    const auto tailPath = folder.dir / "delay-tail.wav";
    REQUIRE(plain.render(project, dryPath));
    REQUIRE(extended.render(project, tailPath));
    WavInfo info;
    const auto samples = floatSamples(tailPath, &info);
    const uint32_t frames = uint32_t(musicalFrames(project, 1, 44100));
    const uint32_t fade = uint32_t((44100 + 100) / 200);
    REQUIRE(info.frames() > frames + 2 * fade);
    CHECK(info.hasFact);
    CHECK(info.factFrames == info.frames());
    const uint32_t tailFrames = info.frames() - frames;
    CHECK(tailFrames > 44100 / 2);
    const auto dry = bytes(dryPath);
    const auto wet = bytes(tailPath);
    const auto dryInfo = parseWav(dry);
    const size_t prefix = size_t(frames - fade) * 8;
    CHECK(wet.substr(info.dataOffset, prefix) == dry.substr(dryInfo.dataOffset, prefix));
    const float silence = 3.16227766e-5f;
    const uint32_t gap = 44100 * 5 / 1000;
    int64_t last = -1, lastGap = 0, largestGap = 0, lastAudible = -1;
    for (uint32_t i = 0; i < tailFrames; ++i) {
        const float level = std::max(std::abs(samples[size_t(frames + i) * 2]),
                                     std::abs(samples[size_t(frames + i) * 2 + 1]));
        if (level >= silence) {
            if (last >= 0) {
                lastGap = int64_t(i) - last;
                largestGap = std::max(largestGap, lastGap);
            }
            last = i;
            lastAudible = i;
        }
    }
    CHECK(largestGap > int64_t(gap));
    REQUIRE(lastAudible >= 0);
    CHECK(uint32_t(lastAudible) + 1 + fade == tailFrames);
    const uint32_t lastSample = (info.frames() - 1) * 2;
    CHECK(samples[lastSample] == 0.f);
    CHECK(samples[lastSample + 1] == 0.f);
}

TEST_CASE("a still-audible tail stops at 30 seconds with a one-second fade") {
    Folder folder;
    auto project = singleNoteProject(100);
    for (int i = 1; i < 16; ++i) setNote(project, 0, i, 48, 100);
    project.tempo = 40;
    project.master = -12;
    project.effects.values[fx::delay] = 100;
    project.effects.values[fx::feedback] = 85;
    project.effects.division = 4;
    Wave extended{44100, 32, 1};
    extended.tail = true;
    const auto path = folder.dir / "cap.wav";
    std::atomic<int> progress{0};
    std::atomic<int> lastProgress{0};
    std::atomic<bool> monotonic{true};
    std::atomic<bool> done{false};
    std::thread watcher([&] {
        while (!done.load()) {
            const int value = progress.load();
            const int previous = lastProgress.load();
            if (value < previous) monotonic.store(false);
            if (value > previous) lastProgress.store(value);
            std::this_thread::yield();
        }
    });
    REQUIRE(extended.render(project, path, nullptr, &progress));
    done.store(true);
    watcher.join();
    CHECK(monotonic.load());
    CHECK(progress.load() == 100);
    WavInfo info;
    const auto samples = floatSamples(path, &info);
    const uint32_t frames = uint32_t(musicalFrames(project, 1, 44100));
    const uint32_t cap = 30 * 44100;
    REQUIRE(info.frames() == frames + cap);
    CHECK(info.factFrames == frames + cap);
    CHECK(info.dataSize == (frames + cap) * 8);
    CHECK(info.riffSize == (frames + cap) * 8 + 50);
    const uint32_t tailStart = frames;
    const uint32_t secondStart = tailStart + cap - 44100;
    float early = 0, veryLate = 0;
    for (uint32_t i = 0; i < 220; ++i) {
        const uint32_t e = secondStart + i;
        const uint32_t v = tailStart + cap - 220 + i;
        early = std::max({early, std::abs(samples[size_t(e) * 2]), std::abs(samples[size_t(e) * 2 + 1])});
        veryLate = std::max({veryLate, std::abs(samples[size_t(v) * 2]), std::abs(samples[size_t(v) * 2 + 1])});
    }
    CHECK(early > 1.e-4f);
    // The final 5 ms is a small fraction of the one-second fade, not a fresh 5 ms ramp.
    CHECK(veryLate < early * 0.05f);
    const uint32_t lastSample = (info.frames() - 1) * 2;
    CHECK(samples[lastSample] == 0.f);
    CHECK(samples[lastSample + 1] == 0.f);
}

TEST_CASE("a muted project gets only the minimum 5 ms tail") {
    Folder folder;
    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    auto project = Project::capture(engine);
    project.mute = true;
    Wave extended{48000, 24, 1};
    extended.tail = true;
    const auto path = folder.dir / "muted.wav";
    REQUIRE(extended.render(project, path));
    const auto data = bytes(path);
    const auto info = parseWav(data);
    const uint32_t frames = uint32_t(musicalFrames(project, 1, 48000));
    const uint32_t fade = uint32_t((48000 + 100) / 200);
    CHECK(info.frames() == frames + fade);
    CHECK(info.dataSize == (frames + fade) * 6);
    CHECK(info.riffSize == data.size() - 8);
    for (size_t i = info.dataOffset + size_t(frames) * 6; i < data.size(); ++i)
        CHECK(data[i] == 0);
}

TEST_CASE("stems with tail share the longest frame count and padding is silent") {
    Folder folder;
    auto project = mixedProject();
    project.tracks[3].mute = true;
    Wave format{48000, 32, 1};
    format.tail = true;
    const auto stems = folder.dir / "tail.stems";
    std::atomic<int> progress{0};
    REQUIRE(format.stems(project, stems, nullptr, &progress));
    CHECK(progress.load() == 100);
    const char* names[]{"01-Acid-A.wav", "02-Acid-B.wav", "03-Drum-08.wav", "04-Drum-09.wav"};
    uint32_t longest = 0;
    std::array<std::string, 4> data{};
    std::array<WavInfo, 4> info{};
    for (int i = 0; i < 4; ++i) {
        data[i] = bytes(stems / names[i]);
        info[i] = parseWav(data[i]);
        longest = std::max(longest, info[i].frames());
    }
    CHECK(longest > uint32_t(musicalFrames(project, 1, 48000)) + 240);
    for (int i = 0; i < 4; ++i) {
        CHECK(info[i].format == 3);
        CHECK(info[i].bits == 32);
        CHECK(info[i].frames() == longest);
        CHECK(info[i].factFrames == longest);
        CHECK(info[i].dataSize == longest * 8);
        CHECK(data[i].size() == 58 + size_t(longest) * 8);
        const auto& stem = data[i];
        const size_t last = size_t(longest) * 8 - 8;
        for (int b = 0; b < 8; ++b) CHECK(stem[info[i].dataOffset + last + b] == 0);
        if (i == 3) {
            const uint32_t ownLength = uint32_t(musicalFrames(project, 1, 48000)) + 240;
            CHECK(std::all_of(stem.begin() + std::ptrdiff_t(info[i].dataOffset + size_t(ownLength) * 8),
                              stem.begin() + std::ptrdiff_t(info[i].dataOffset + size_t(longest) * 8),
                              [](unsigned char byte) { return byte == 0; }));
        }
    }
}

TEST_CASE("cancelling during the tail removes staging and preserves an earlier file") {
    Folder folder;
    auto project = singleNoteProject(100);
    project.tempo = 40;
    project.master = -12;
    project.effects.values[fx::delay] = 100;
    project.effects.values[fx::feedback] = 85;
    project.effects.division = 4;

    const auto destination = folder.dir / "keep.wav";
    std::ofstream(destination, std::ios::binary) << "previous export";
    const auto saved = bytes(destination);
    Wave extended{44100, 24, 1};
    extended.tail = true;
    std::atomic<bool> cancel{false};
    std::atomic<int> progress{0};
    std::atomic<bool> ready{false};
    std::atomic<bool> done{false};
    std::atomic<bool> monotonic{true};
    std::thread watcher([&] {
        ready.store(true);
        int previous = 0;
        while (!done.load()) {
            const int value = progress.load();
            if (value < previous) monotonic.store(false);
            if (value > previous) previous = value;
            if (value > 50) cancel.store(true);
            std::this_thread::yield();
        }
    });
    while (!ready.load()) std::this_thread::yield();
    CHECK_FALSE(extended.render(project, destination, &cancel, &progress));
    done.store(true);
    watcher.join();
    CHECK(monotonic.load());
    CHECK(progress.load() < 100);
    CHECK(bytes(destination) == saved);
    int entries = 0;
    for (const auto& entry : fs::directory_iterator(folder.dir)) {
        (void)entry;
        ++entries;
    }
    CHECK(entries == 1);

    const auto stemFolder = folder.dir / "cancel.stems";
    cancel.store(false);
    progress.store(0);
    done.store(false);
    ready.store(false);
    monotonic.store(true);
    Wave stemFormat{48000, 32, 1};
    stemFormat.tail = true;
    std::thread stemWatcher([&] {
        ready.store(true);
        int previous = 0;
        while (!done.load()) {
            const int value = progress.load();
            if (value < previous) monotonic.store(false);
            if (value > previous) previous = value;
            if (value > 12) cancel.store(true);
            std::this_thread::yield();
        }
    });
    while (!ready.load()) std::this_thread::yield();
    CHECK_FALSE(stemFormat.stems(project, stemFolder, &cancel, &progress));
    done.store(true);
    stemWatcher.join();
    CHECK(monotonic.load());
    CHECK(progress.load() < 100);
    CHECK_FALSE(fs::exists(stemFolder));
    entries = 0;
    for (const auto& entry : fs::directory_iterator(folder.dir)) {
        (void)entry;
        ++entries;
    }
    CHECK(entries == 1);
}

TEST_CASE("ringOut freezes the sequencer while released voices and effects keep running") {
    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    engine.prepare(48000);
    engine.play();
    float left[512], right[512];
    float* planes[]{left, right};
    for (int i = 0; i < 4; ++i) engine.render(planes, 2, 512);
    const int step = engine.step();
    const int position = engine.tracks[0].position.load();
    engine.ringOut();
    bool audible = false;
    for (int block = 0; block < 100; ++block) {
        engine.render(planes, 2, 512);
        CHECK(engine.step() == step);
        CHECK(engine.tracks[0].position.load() == position);
        for (int i = 0; i < 512; ++i) {
            REQUIRE(std::isfinite(left[i]));
            REQUIRE(std::isfinite(right[i]));
            if (std::abs(left[i]) > 1.e-5f || std::abs(right[i]) > 1.e-5f) audible = true;
        }
    }
    CHECK(audible);
}

TEST_CASE("WAV frame and header arithmetic covers the longest song and 32-bit counters") {
    const int steps = Song::capacity * 128;
    CHECK(steps == 8192);
    CHECK(waveFrames(steps, 50, 40, 96000) == 294912000);
    const std::int64_t total = waveFrames(steps, 50, 40, 96000) + 30LL * 96000;
    CHECK(total == 297792000);
    const auto floats = waveSizes(total, 32);
    CHECK(floats.headerBytes == 58);
    CHECK(floats.dataBytes == 2382336000ULL);
    CHECK(floats.riffBytes == 2382336050ULL);
    CHECK(floats.dataBytes <= std::numeric_limits<uint32_t>::max());
    CHECK(floats.riffBytes <= std::numeric_limits<uint32_t>::max());
    const auto pcm24 = waveSizes(total, 24);
    CHECK(pcm24.headerBytes == 44);
    CHECK(pcm24.dataBytes == 1786752000ULL);
    CHECK(pcm24.riffBytes == 1786752036ULL);
    const auto pcm16 = waveSizes(total, 16);
    CHECK(pcm16.headerBytes == 44);
    CHECK(pcm16.dataBytes == 1191168000ULL);
    CHECK(pcm16.riffBytes == 1191168036ULL);
    const int64_t oddUnits = int64_t(2049 / 2) * 100 + 75;
    const int64_t oddFrames = (oddUnits * 15 * 44100 + 50 * 137 - 1) / (50 * 137);
    CHECK(waveFrames(2049, 75, 137, 44100) == oddFrames);
}

TEST_CASE("long songs over 128 bars render WAV, stems and MIDI with matching length and notes") {
    Folder folder;
    auto project = singleNoteProject();
    project.tempo = 300;
    project.swing = 50;
    project.master = -30;
    project.song = Song{};
    project.song.enabled = true;
    project.song.length = 17;
    for (int i = 0; i < 16; ++i)
        project.song.scenes[i] = {{0, Scene::rest, Scene::rest, Scene::rest}, 8, 0, false};
    project.song.scenes[16] = {{0, Scene::rest, Scene::rest, Scene::rest}, 1, 1, false};
    REQUIRE(project.song.steps() == 2049);
    REQUIRE(project.song.bars() == 129);

    const int rate = 44100;
    const auto expectedFrames = uint64_t(waveFrames(project.song.steps(), project.swing, project.tempo, rate));
    Wave wave{rate, 16, 1};
    const auto wavPath = folder.dir / "long.wav";
    REQUIRE(wave.render(project, wavPath));
    const auto wav = bytes(wavPath);
    const auto wavInfo = parseWav(wav);
    CHECK(wavInfo.frames() == expectedFrames);
    CHECK(wavInfo.bits == 16);
    CHECK(wavInfo.rate == uint32_t(rate));
    CHECK(wav.size() == 44 + size_t(expectedFrames) * 4);

    const auto midiPath = folder.dir / "long.mid";
    midi::exportSequence(midiPath, project, 1);
    const auto tracks = parseMidi(bytes(midiPath));
    REQUIRE(tracks.size() == 5);
    for (const auto& track : tracks)
        CHECK(track.endTick == std::uint64_t(2049) * 2400);
    CHECK(tracks[1].notes == 129);
    CHECK(tracks[2].notes == 0);
    CHECK(tracks[3].notes == 0);
    CHECK(tracks[4].notes == 0);

    Wave stemFormat{rate, 32, 1};
    const auto stemFolder = folder.dir / "long.stems";
    REQUIRE(stemFormat.stems(project, stemFolder));
    const char* names[]{"01-Acid-A.wav", "02-Acid-B.wav", "03-Drum-08.wav", "04-Drum-09.wav"};
    for (const auto* name : names) {
        const auto path = stemFolder / name;
        CHECK(fs::file_size(path) == 58 + size_t(expectedFrames) * 8);
        std::ifstream in(path, std::ios::binary);
        std::string head(58, '\0');
        REQUIRE(bool(in.read(head.data(), 58)));
        CHECK(little(head, 20, 2) == 3);
        CHECK(little(head, 46) == expectedFrames);
        CHECK(little(head, 54) == uint32_t(expectedFrames * 8));
        CHECK(little(head, 4) == uint32_t(expectedFrames * 8 + 50));
        in.seekg(-8, std::ios::end);
        std::array<char, 8> tail{};
        REQUIRE(bool(in.read(tail.data(), 8)));
        CHECK(std::all_of(tail.begin(), tail.end(), [](char c) { return c == 0; }));
    }
}

TEST_CASE("stems stay dry and byte-identical whatever sends are, with and without tail") {
    Folder folder;
    auto project = singleNoteProject(10);
    setNote(project, 2, 0, 36, 60);
    project.tempo = 300;
    project.effects = fx::Settings{};
    auto wet = project;
    for (auto& track : wet.tracks) {
        track.delaySend = 100;
        track.reverbSend = 100;
    }
    for (bool tail : {false, true}) {
        CAPTURE(tail);
        Wave format{48000, 32, 1};
        format.tail = tail;
        const auto dryFolder = folder.dir / (tail ? "dry-tail.stems" : "dry.stems");
        const auto wetFolder = folder.dir / (tail ? "wet-tail.stems" : "wet.stems");
        REQUIRE(format.stems(project, dryFolder));
        REQUIRE(format.stems(wet, wetFolder));
        const char* names[]{"01-Acid-A.wav", "02-Acid-B.wav", "03-Drum-08.wav", "04-Drum-09.wav"};
        for (const auto* name : names)
            CHECK(bytes(dryFolder / name) == bytes(wetFolder / name));
    }
    Wave mixed{48000, 32, 1};
    REQUIRE(mixed.render(project, folder.dir / "dry.wav"));
    REQUIRE(mixed.render(wet, folder.dir / "wet.wav"));
    CHECK(bytes(folder.dir / "dry.wav") != bytes(folder.dir / "wet.wav"));
}

TEST_CASE("mixed Tail includes the send ring-out and stops after decay") {
    Folder folder;
    auto project = singleNoteProject(10);
    project.effects = fx::Settings{};
    project.effects.division = 2;
    project.effects.values[fx::feedback] = 50;
    project.effects.values[fx::decay] = 60;
    project.tracks[0].delaySend = 100;
    project.tracks[0].reverbSend = 100;
    auto dry = project;
    dry.tracks[0].delaySend = 0;
    dry.tracks[0].reverbSend = 0;
    Wave plain{48000, 32, 1};
    Wave extended{48000, 32, 1};
    extended.tail = true;
    const auto dryPath = folder.dir / "dry-tail.wav";
    const auto wetPath = folder.dir / "send-tail.wav";
    REQUIRE(plain.render(dry, dryPath));
    REQUIRE(extended.render(dry, dryPath));
    REQUIRE(extended.render(project, wetPath));
    const auto dryBytes = bytes(dryPath);
    const auto wetBytes = bytes(wetPath);
    const auto dryInfo = parseWav(dryBytes);
    auto wetInfo = parseWav(wetBytes);
    const uint32_t musical = uint32_t(musicalFrames(project, 1, 48000));
    const uint32_t fade = uint32_t((48000 + 100) / 200);
    CHECK(wetInfo.frames() > musical + fade);
    CHECK(wetInfo.frames() > dryInfo.frames() + 48000 / 4);
    CHECK(wetInfo.frames() < musical + uint32_t(30 * 48000));
    CHECK(wetInfo.dataSize == wetInfo.frames() * 8);
    CHECK(wetInfo.riffSize == wetBytes.size() - 8);
    const auto samples = floatSamples(wetPath, &wetInfo);
    const float silence = 3.16227766e-5f;
    uint32_t lastAudible = 0;
    for (uint32_t i = 0; i < wetInfo.frames(); ++i) {
        const float level = std::max(std::abs(samples[size_t(i) * 2]), std::abs(samples[size_t(i) * 2 + 1]));
        if (level >= silence) lastAudible = i;
    }
    CHECK(lastAudible + 1 + fade == wetInfo.frames());
    const uint32_t lastSample = (wetInfo.frames() - 1) * 2;
    CHECK(samples[lastSample] == 0.f);
    CHECK(samples[lastSample + 1] == 0.f);
}

TEST_CASE("send tails respect the 30 second cap with a one second fade") {
    Folder folder;
    auto project = singleNoteProject(100);
    for (int i = 1; i < 16; ++i) setNote(project, 0, i, 48, 100);
    project.tempo = 40;
    project.master = -12;
    project.effects = fx::Settings{};
    project.effects.division = 4;
    project.effects.values[fx::feedback] = 85;
    project.effects.values[fx::decay] = 100;
    project.tracks[0].delaySend = 100;
    project.tracks[0].reverbSend = 100;
    Wave extended{44100, 32, 1};
    extended.tail = true;
    const auto path = folder.dir / "send-cap.wav";
    REQUIRE(extended.render(project, path));
    WavInfo info;
    const auto samples = floatSamples(path, &info);
    const uint32_t frames = uint32_t(musicalFrames(project, 1, 44100));
    const uint32_t cap = 30 * 44100;
    REQUIRE(info.frames() == frames + cap);
    CHECK(info.factFrames == frames + cap);
    CHECK(info.dataSize == (frames + cap) * 8);
    CHECK(info.riffSize == (frames + cap) * 8 + 50);
    float early = 0, veryLate = 0;
    const uint32_t secondStart = frames + cap - 44100;
    for (uint32_t i = 0; i < 220; ++i) {
        const uint32_t e = secondStart + i;
        const uint32_t v = frames + cap - 220 + i;
        early = std::max({early, std::abs(samples[size_t(e) * 2]), std::abs(samples[size_t(e) * 2 + 1])});
        veryLate = std::max({veryLate, std::abs(samples[size_t(v) * 2]), std::abs(samples[size_t(v) * 2 + 1])});
    }
    CHECK(early > 1.e-4f);
    CHECK(veryLate < early * 0.05f);
    const uint32_t lastSample = (info.frames() - 1) * 2;
    CHECK(samples[lastSample] == 0.f);
    CHECK(samples[lastSample + 1] == 0.f);
}
