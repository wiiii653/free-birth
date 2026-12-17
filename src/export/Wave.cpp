#include "Wave.h"
#include "project/AtomicFile.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <memory>
#include <random>
#include <stdexcept>
#include <vector>
#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif

namespace fb {
namespace {
constexpr float tailSilence = 3.16227766e-5f; // -90 dBFS
constexpr int tailCapSeconds = 30;
constexpr int tailQuietSeconds = 2; // longer than the 1.5 s maximum delay interval

void padWave(const std::filesystem::path& path, std::int64_t fromFrames, std::int64_t toFrames) {
    if (toFrames <= fromFrames) return;
#ifdef _WIN32
    std::FILE* file = _wfopen(path.c_str(), L"r+b");
#else
    std::FILE* file = std::fopen(path.c_str(), "r+b");
#endif
    if (!file) throw std::runtime_error("Cannot extend stem file.");
    auto fail = [&]() {
        std::fclose(file);
        throw std::runtime_error("Cannot extend stem file.");
    };
    if (std::fseek(file, 0, SEEK_END) != 0) fail();
    std::array<unsigned char, 4096> zeros{};
    for (std::int64_t left = (toFrames - fromFrames) * 8; left > 0;) {
        const size_t count = size_t(std::min<std::int64_t>(left, std::int64_t(zeros.size())));
        if (std::fwrite(zeros.data(), 1, count, file) != count) fail();
        left -= std::int64_t(count);
    }
    const uint32_t dataBytes = uint32_t(uint64_t(toFrames) * 8);
    auto patch = [&](long offset, uint32_t value) {
        unsigned char bytes[4]{};
        for (int i = 0; i < 4; ++i) bytes[i] = static_cast<unsigned char>(value >> (8 * i));
        return std::fseek(file, offset, SEEK_SET) == 0 && std::fwrite(bytes, 1, 4, file) == 4;
    };
    if (!patch(4, dataBytes + 50) || !patch(46, uint32_t(toFrames)) || !patch(54, dataBytes)) fail();
    if (std::fflush(file) != 0) fail();
#ifdef _WIN32
    const int synced = _commit(_fileno(file));
#else
    const int synced = fsync(fileno(file));
#endif
    const int closed = std::fclose(file);
    if (synced || closed) throw std::runtime_error("Cannot sync stem file.");
}
}

int quantizeSample(float value, int bits) noexcept {
    const int maximum = (1 << (bits - 1)) - 1;
    if (std::isnan(value)) return 0;
    const float top = float(maximum);
    const float scaled = value >= 1.f ? top : value <= -1.f ? -top : value * top;
    const long rounded = std::lround(scaled);
    return int(std::clamp<long>(rounded, -maximum, maximum));
}

float TpdfDither::next() noexcept {
    auto uniform = [this]() noexcept {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return float(state >> 8) * (1.f / 16777216.f) - 0.5f;
    };
    return uniform() + uniform();
}

bool Wave::render(const Project& p, const std::filesystem::path& file, const std::atomic<bool>* cancel,
                  std::atomic<int>* progress) const {
    return write(p, file, cancel, progress, -1);
}

bool Wave::stems(const Project& p, const std::filesystem::path& folder, const std::atomic<bool>* cancel,
                 std::atomic<int>* progress) const {
    namespace fs = std::filesystem;
    if (fs::exists(folder)) throw std::runtime_error("Choose a new folder name for stems.");
    auto stage = folder;
    stage += "." + std::to_string(std::random_device{}()) + ".tmp";
    if (!fs::create_directory(stage)) throw std::runtime_error("Cannot create stem directory.");
    struct Cleanup {
        fs::path dir;
        ~Cleanup() {
            std::error_code ec;
            if (!dir.empty()) fs::remove_all(dir, ec);
        }
    } cleanup{stage};
    const char* names[]{"01-Acid-A.wav", "02-Acid-B.wav", "03-Drum-08.wav", "04-Drum-09.wav"};
    Wave format{rate, 32, bars};
    format.dither = dither;
    format.tail = tail;
    std::array<std::int64_t, 4> lengths{};
    for (int i = 0; i < 4; ++i)
        if (!format.write(p, stage / names[i], cancel, progress, i, &lengths[i])) return false;
    if (tail) {
        const auto longest = *std::max_element(lengths.begin(), lengths.end());
        for (int i = 0; i < 4; ++i)
            padWave(stage / names[i], lengths[i], longest);
    }
    if (cancel && cancel->load()) return false;
    if (fs::exists(folder)) throw std::runtime_error("Stem destination already exists.");
    fs::rename(stage, folder);
    cleanup.dir.clear();
    if (progress) progress->store(100);
    return true;
}

bool Wave::write(const Project& p, const std::filesystem::path& file, const std::atomic<bool>* cancel,
                 std::atomic<int>* progress, int stem, std::int64_t* framesOut) const {
    if (p.missing()) throw std::runtime_error("Relink or clear missing samples in Sampler before exporting.");
    const int duration = p.song.enabled ? p.song.bars() : bars;
    if ((rate != 44100 && rate != 48000 && rate != 96000) || (bits != 16 && bits != 24 && bits != 32)
        || duration < 1 || duration > 128 || p.tempo < Clock::minBpm || p.tempo > Clock::maxBpm)
        throw std::invalid_argument("Invalid render settings.");
    auto engine = std::make_unique<Engine>();
    p.apply(*engine);
    engine->prepare(rate);
    engine->play();
    const int steps = p.song.enabled ? p.song.steps() : 16 * bars;
    const auto units = int64_t(steps / 2) * 100 + (steps % 2) * p.swing;
    const int frames = int((units * 15 * rate + 50 * p.tempo - 1) / (50 * p.tempo));
    const int stride = bits / 4;
    const bool floating = bits == 32;
    const bool dither16 = dither && bits == 16;
    const int headerBytes = floating ? 58 : 44;
    auto report = [&](int value) {
        if (!progress) return;
        const int scaled = stem < 0 ? value : (100 * stem + value) / 4;
        int current = progress->load();
        while (current < scaled && !progress->compare_exchange_weak(current, scaled)) {}
    };
    auto makeHeader = [&](std::array<unsigned char, 64>& header, int64_t totalFrames) {
        size_t at = 0;
        auto put = [&](uint32_t value, int bytes) {
            for (int i = 0; i < bytes; ++i)
                header[at++] = static_cast<unsigned char>(value >> (8 * i));
        };
        auto tag = [&](const char* chunk) {
            for (int i = 0; i < 4; ++i) header[at++] = static_cast<unsigned char>(chunk[i]);
        };
        const uint32_t size = uint32_t(uint64_t(totalFrames) * uint64_t(stride));
        tag("RIFF");
        put(size + (floating ? 50 : 36), 4);
        tag("WAVE");
        tag("fmt ");
        put(floating ? 18 : 16, 4);
        put(floating ? 3 : 1, 2);
        put(2, 2);
        put(uint32_t(rate), 4);
        put(uint32_t(rate * stride), 4);
        put(uint32_t(stride), 2);
        put(uint32_t(bits), 2);
        if (floating) {
            put(0, 2);
            tag("fact");
            put(4, 4);
            put(uint32_t(totalFrames), 4);
        }
        tag("data");
        put(size, 4);
        return int(at);
    };
    const int fade = (rate + 100) / 200;
    const int tailCap = tailCapSeconds * rate;
    AtomicFile out(file);
    std::array<unsigned char, 4096> buffer{};
    size_t index = 0;
    auto putSample = [&](uint32_t value, int bytes) {
        for (int i = 0; i < bytes; ++i)
            buffer[index++] = static_cast<unsigned char>(value >> (8 * i));
    };
    TpdfDither noise;
    noise.reset();
    auto emit = [&](float value) {
        if (floating) {
            putSample(std::bit_cast<uint32_t>(value), 4);
            return;
        }
        float shifted = value;
        if (dither16) shifted += noise.next() / 32767.f;
        putSample(uint32_t(quantizeSample(shifted, bits)), bits / 8);
    };
    std::array<unsigned char, 64> header{};
    const int headerSize = makeHeader(header, frames);
    out.write(header.data(), headerSize);
    float left[512], right[512];
    float* channels[] = {left, right};
    for (int start = 0; start < frames; start += 512) {
        if (cancel && cancel->load()) return false;
        const int count = std::min(frames - start, 512);
        engine->render(channels, 2, count, stem);
        index = 0;
        for (int i = 0; i < count; ++i) {
            const int pos = start + i;
            const float fadeOut = std::min(1.f, float(frames - pos - 1) / fade);
            const float fadeIn = std::min(1.f, float(pos) / fade);
            float outLeft, outRight;
            if (stem >= 0) {
                const float gain = tail ? fadeIn : std::min(fadeOut, fadeIn);
                outLeft = left[i] * gain;
                outRight = right[i] * gain;
            } else {
                const float gain = tail ? 1.f : fadeOut;
                outLeft = std::clamp(left[i] * gain, -1.f, 1.f);
                outRight = std::clamp(right[i] * gain, -1.f, 1.f);
            }
            emit(outLeft);
            emit(outRight);
        }
        out.write(buffer.data(), index);
        if (tail) report(int(int64_t(start + count) * 50 / frames));
        else report(int(int64_t(start + count) * 99 / frames));
    }
    if (cancel && cancel->load()) return false;
    std::int64_t totalFrames = frames;
    if (tail) {
        const int quietFrames = tailQuietSeconds * rate;
        std::vector<float> ring;
        engine->ringOut();
        int lastAudible = -1, quiet = 0, rendered = 0;
        bool ended = false;
        while (rendered < tailCap) {
            if (cancel && cancel->load()) return false;
            const int count = std::min(tailCap - rendered, 512);
            engine->render(channels, 2, count, stem);
            const size_t base = ring.size();
            ring.resize(base + size_t(count) * 2);
            for (int i = 0; i < count; ++i) {
                const float l = left[i], r = right[i];
                ring[base + size_t(i) * 2] = l;
                ring[base + size_t(i) * 2 + 1] = r;
                if (std::max(std::abs(l), std::abs(r)) >= tailSilence) {
                    lastAudible = rendered + i;
                    quiet = 0;
                } else {
                    ++quiet;
                }
            }
            rendered += count;
            report(50 + int(int64_t(rendered) * 49 / tailCap));
            if (quiet >= quietFrames) {
                ended = true;
                break;
            }
        }
        int tailFrames;
        bool longFade = false;
        if (ended) {
            tailFrames = lastAudible < 0 ? fade : lastAudible + 1 + fade;
            if (tailFrames > tailCap) {
                tailFrames = tailCap;
                longFade = true;
            }
        } else {
            tailFrames = tailCap;
            longFade = true;
        }
        const int fadeLength = longFade ? rate : fade;
        const int fadeStart = longFade ? tailCap - rate : lastAudible + 1;
        for (int start = 0; start < tailFrames; start += 512) {
            const int count = std::min(tailFrames - start, 512);
            index = 0;
            for (int i = 0; i < count; ++i) {
                const int pos = start + i;
                const float gain = pos < fadeStart ? 1.f
                                                   : float(int64_t(fadeStart + fadeLength - 1) - pos)
                                                         / float(fadeLength);
                const float l = ring[size_t(pos) * 2];
                const float r = ring[size_t(pos) * 2 + 1];
                if (stem >= 0) {
                    emit(l * gain);
                    emit(r * gain);
                } else {
                    emit(std::clamp(l * gain, -1.f, 1.f));
                    emit(std::clamp(r * gain, -1.f, 1.f));
                }
            }
            out.write(buffer.data(), index);
        }
        totalFrames += tailFrames;
        if (cancel && cancel->load()) return false;
        makeHeader(header, totalFrames);
        out.patch(0, header.data(), headerBytes);
    }
    if (cancel && cancel->load()) return false;
    out.commit(false);
    if (framesOut) *framesOut = totalFrames;
    if (stem < 0) report(100);
    return true;
}
}
