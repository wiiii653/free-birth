#pragma once
#include "project/Project.h"
#include <cstdint>

namespace fb {
// Round a normalized sample to symmetric 16- or 24-bit PCM and clamp it to full scale.
int quantizeSample(float value, int bits) noexcept;

// Deterministic triangular noise in 16-bit LSB units, range [-1, 1].
class TpdfDither {
public:
    void reset() noexcept { state = 0x9e3779b9u; }
    float next() noexcept;
private:
    std::uint32_t state = 0x9e3779b9u;
};

// Musical frame count for a swung sequence of sixteenths.
std::int64_t waveFrames(int steps, int swing, int tempo, int rate) noexcept;
// Byte counts for a stereo WAV with the given frame count and bit depth.
struct WaveSizes {
    int headerBytes = 0;
    std::uint64_t dataBytes = 0, riffBytes = 0;
};
WaveSizes waveSizes(std::int64_t totalFrames, int bits) noexcept;

struct Wave {
    int rate = 48000, bits = 24, bars = 4;
    bool dither = false, tail = false;
    bool stems(const Project&, const std::filesystem::path&, const std::atomic<bool>* cancel = nullptr,
               std::atomic<int>* progress = nullptr) const;
    bool render(const Project&, const std::filesystem::path&, const std::atomic<bool>* cancel = nullptr,
                std::atomic<int>* progress = nullptr) const;
private:
    bool write(const Project&, const std::filesystem::path&, const std::atomic<bool>*,
               std::atomic<int>*, int stem, std::int64_t* framesOut = nullptr) const;
};
}
