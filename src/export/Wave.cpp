#include "Wave.h"
#include "project/AtomicFile.h"
#include <bit>
#include <algorithm>
#include <cmath>
#include <memory>
#include <random>

namespace fb {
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
    const char* names[]{"01-Acid-A.wav", "02-Acid-B.wav", "03-Kit-808.wav", "04-Kit-909.wav"};
    const Wave format{rate, 32, bars};
    for (int i = 0; i < 4; ++i)
        if (!format.write(p, stage / names[i], cancel, progress, i)) return false;
    if (cancel && cancel->load()) return false;
    if (fs::exists(folder)) throw std::runtime_error("Stem destination already exists.");
    fs::rename(stage, folder);
    cleanup.dir.clear();
    return true;
}

bool Wave::write(const Project& p, const std::filesystem::path& file, const std::atomic<bool>* cancel,
                 std::atomic<int>* progress, int stem) const {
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
    const int stride = bits / 4, size = frames * stride;
    const bool floating = bits == 32;
    AtomicFile out(file);
    std::array<unsigned char, 4096> buffer{};
    size_t index = 0;
    auto put = [&](uint32_t value, int bytes) {
        for (int i = 0; i < bytes; ++i)
            buffer[index++] = static_cast<unsigned char>(value >> (8 * i));
    };
    auto tag = [&](const char* chunk) {
        for (int i = 0; i < 4; ++i) buffer[index++] = chunk[i];
    };
    tag("RIFF");
    put(size + (floating ? 50 : 36), 4);
    tag("WAVE");
    tag("fmt ");
    put(floating ? 18 : 16, 4);
    put(floating ? 3 : 1, 2);
    put(2, 2);
    put(rate, 4);
    put(rate * stride, 4);
    put(stride, 2);
    put(bits, 2);
    if (floating) {
        put(0, 2);
        tag("fact");
        put(4, 4);
        put(frames, 4);
    }
    tag("data");
    put(size, 4);
    out.write(buffer.data(), index);

    float left[512], right[512];
    float* channels[] = {left, right};
    const int fade = (rate + 100) / 200;
    for (int start = 0; start < frames; start += 512) {
        if (cancel && cancel->load()) return false;
        int count = std::min(frames - start, 512);
        engine->render(channels, 2, count, stem);
        index = 0;
        for (int i = 0; i < count; ++i) {
            const float tail = std::min(1.f, float(frames - start - i - 1) / fade);
            const float stemFade = std::min(tail, float(start + i) / fade);
            for (auto channel : channels) {
                const float value = stem >= 0 ? channel[i] * stemFade : std::clamp(channel[i] * tail, -1.f, 1.f);
                if (floating) put(std::bit_cast<uint32_t>(value), 4);
                else put(uint32_t(std::lround(value * ((1 << (bits - 1)) - 1))), bits / 8);
            }
        }
        out.write(buffer.data(), index);
        if (progress) {
            const int percent = int(int64_t(start + count) * 100 / frames);
            progress->store(stem < 0 ? percent : (100 * stem + percent) / 4);
        }
    }
    if (cancel && cancel->load()) return false;
    out.commit(false);
    return true;
}
}
