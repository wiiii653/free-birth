#include "Wave.h"
#include "project/AtomicFile.h"
#include <bit>
#include <memory>

namespace fb {
bool Wave::render(const Project& p, const std::filesystem::path& file, const std::atomic<bool>* cancel,
                  std::atomic<int>* progress) const {
    if ((rate != 44100 && rate != 48000 && rate != 96000) || (bits != 16 && bits != 24 && bits != 32)
        || bars < 1 || bars > 128 || p.tempo < Clock::minBpm || p.tempo > Clock::maxBpm)
        throw std::invalid_argument("Invalid render settings.");
    auto engine = std::make_unique<Engine>();
    p.apply(*engine);
    engine->prepare(rate);
    engine->play();
    const int frames = int((int64_t(bars) * 240 * rate + p.tempo - 1) / p.tempo);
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
        engine->render(channels, 2, count);
        index = 0;
        for (int i = 0; i < count; ++i) {
            const float tail = std::min(1.f, float(frames - start - i - 1) / fade);
            for (auto channel : channels) {
                const float value = std::clamp(channel[i] * tail, -1.f, 1.f);
                if (floating) put(std::bit_cast<uint32_t>(value), 4);
                else put(uint32_t(std::lround(value * ((1 << (bits - 1)) - 1))), bits / 8);
            }
        }
        out.write(buffer.data(), index);
        if (progress) progress->store(int(int64_t(start + count) * 100 / frames));
    }
    if (cancel && cancel->load()) return false;
    out.commit(false);
    return true;
}
}
