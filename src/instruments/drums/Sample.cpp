#include "Sample.h"
#include "project/AtomicFile.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <fstream>
#include <stdexcept>

namespace fb::drums {
namespace fs = std::filesystem;
namespace {
void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}
constexpr int maxFrames = 960000;
}
Sample Sample::create(std::string name, int rate, std::vector<float> data) {
    require(rate >= 8000 && rate <= 192000, "Use a rate between 8 and 192 kHz.");
    require(data.size() >= 2 && data.size() <= size_t(std::min(maxFrames, 10 * rate)),
            "Use a one-shot up to 10 seconds and 960000 frames.");
    require(!name.empty() && name.size() <= 255 && name.find_first_of("\r\n\0", 0, 3) == name.npos, "Invalid sample name.");
    float peak = 0;
    // A stable content key for collecting identical mono audio only, not a signature.
    std::uint64_t hash = 14695981039346656037ull ^ rate;
    for (float& x : data) {
        if (x == 0.f) x = 0.f;
        require(std::isfinite(x) && std::abs(x) <= 1, "WAV contains invalid or over-range audio.");
        peak = std::max(peak, std::abs(x));
        hash = (hash ^ std::bit_cast<std::uint32_t>(x)) * 1099511628211ull;
    }
    if (!hash) hash = 1;
    return {std::make_shared<const Audio>(Audio{rate, std::move(data), peak, hash}), std::move(name), hash};
}

Sample Sample::load(const fs::path& path) {
    require(fs::is_regular_file(path), "Choose a regular WAV file.");
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    const auto size = in.tellg();
    require(size >= 44 && size <= 16 * 1024 * 1024, "Expected a WAV file up to 16 MiB.");
    std::vector<unsigned char> data(static_cast<size_t>(size));
    in.seekg(0);
    require(bool(in.read(reinterpret_cast<char*>(data.data()), std::streamsize(data.size()))), "Incomplete WAV.");
    auto word = [&](size_t offset, int bytes = 4) {
        std::uint32_t x = 0;
        for (int i = 0; i < bytes; ++i) x |= std::uint32_t(data[offset + i]) << (8 * i);
        return x;
    };
    require(word(0) == 0x46464952 && word(8) == 0x45564157 && word(4) == data.size() - 8,
            "Expected a complete RIFF/WAVE file.");
    size_t format = 0, begin = 0, count = 0;
    for (size_t pos = 12; pos < data.size();) {
        require(data.size() - pos >= 8, "Short WAV header.");
        const auto tag = word(pos);
        const size_t n = word(pos + 4);
        pos += 8;
        require(n + (n & 1) <= data.size() - pos, "Truncated WAV chunk.");
        if (tag == 0x20746d66) {
            require(!format && n >= 16, "Invalid WAV format chunk.");
            format = pos;
        } else if (tag == 0x61746164) {
            require(!begin, "Multiple WAV data chunks.");
            begin = pos;
            count = n;
        }
        pos += n + (n & 1);
    }
    require(format && begin, "WAV needs format and data chunks.");
    const auto code = word(format, 2), channels = word(format + 2, 2), rate = word(format + 4);
    const auto bits = word(format + 14, 2);
    require((channels == 1 || channels == 2) && ((code == 1 && (bits == 16 || bits == 24 || bits == 32))
        || (code == 3 && bits == 32)), "Use mono or stereo WAV, 16/24/32-bit PCM or 32-bit float.");
    const unsigned stride = channels * (bits / 8);
    require(rate >= 8000 && rate <= 192000 && word(format + 12, 2) == stride
            && word(format + 8) == stride * rate && count % stride == 0 && count / stride <= maxFrames
            && count / stride <= 10 * rate, "Check WAV rate, frame size and 10 second / 960000 frame limit.");
    std::vector<float> pcm(count / stride);
    for (auto& sample : pcm) {
        double sum = 0;
        for (unsigned c = 0; c < channels; ++c) {
            const auto v = word(begin, bits / 8);
            begin += bits / 8;
            const double x = code == 3 ? std::bit_cast<float>(v)
                : std::bit_cast<std::int32_t>(v << (32 - bits)) / 2147483648.0;
            require(std::isfinite(x) && std::abs(x) <= 1, "Nonfinite or clipped float WAV.");
            sum += x;
        }
        sample = float(sum / channels);
    }
    auto name = path.filename().u8string();
    return create(std::string(name.begin(), name.end()), int(rate), std::move(pcm));
}

std::string Sample::filename(std::uint64_t key) { return std::to_string(key) + ".wav"; }

void Sample::collect(const fs::path& dir) const {
    if (!audio) return;
    if (!fs::exists(dir)) fs::create_directory(dir);
    require(fs::is_directory(fs::symlink_status(dir)), "Use a regular Natterjack Samples folder.");
    const auto path = dir / filename(id);
    const auto status = fs::symlink_status(path);
    if (fs::exists(status)) {
        require(fs::is_regular_file(status), "Invalid collected sample destination.");
        const auto old = load(path);
        require(old.audio->rate == audio->rate && old.audio->pcm == audio->pcm,
                "Collected sample conflict. Save into a new folder.");
        return;
    }
    AtomicFile file(path);
    const auto bytes = std::uint32_t(audio->pcm.size() * 4);
    auto put = [&](std::uint32_t v) {
        unsigned char b[4]{};
        for (int i = 0; i < 4; ++i) b[i] = static_cast<unsigned char>(v >> (8 * i));
        file.write(b, 4);
    };
    file.write("RIFF", 4); put(50 + bytes);
    file.write("WAVEfmt ", 8); put(18); put(0x10003); put(audio->rate); put(4 * audio->rate);
    put(0x200004); file.write("\0\0fact", 6); put(4); put(bytes / 4);
    file.write("data", 4); put(bytes);
    if constexpr (std::endian::native == std::endian::little) file.write(audio->pcm.data(), bytes);
    else for (float x : audio->pcm) put(std::bit_cast<std::uint32_t>(x));
    file.commit(false);
}

void Reader::start(const Sample& s, Tone tone, int rate) noexcept {
    *this = {};
    if (!s.audio) return;
    const auto& a = *s.audio;
    const int n = int(a.pcm.size());
    first = std::clamp(int(std::int64_t(s.start) * n / 10000), 0, n - 2);
    last = std::clamp(int(std::int64_t(s.end) * n / 10000) - 1, first + 1, n - 1);
    speed = std::exp2(tone.pitch / 12.0) * a.rate / rate;
    length = int((last - first) / speed) + 1;
    position = tone.reverse ? last : first;
    if (tone.reverse) speed = -speed;
    scale = std::pow(10., std::clamp(s.gain, -36, 12) / 20.);
    if (s.normalize && a.peak > 1e-12f) scale /= a.peak;
    rise = 1000.0 / (rate * double(std::clamp(s.attack, 1, 500)));
    release = 1000.0 / (rate * double(std::clamp(s.fade, 1, 1000)));
    decay = std::exp(-std::max(0, 200 - tone.decay) * 0.01 / length);
}

float Reader::next(const Audio& a) noexcept {
    if (age >= length || last >= int(a.pcm.size())) return 0;
    const double p = std::clamp(position, double(first), double(last));
    const auto i = int(p);
    const float sample = std::lerp(a.pcm[i], a.pcm[std::min(i + 1, last)], float(p - i));
    const double envelope = std::min({1., age * rise, (length - age - 1) * release});
    position += speed;
    ++age;
    const float out = float(scale * sample * envelope);
    scale *= decay;
    return out;
}

void Preview::block(int rate) noexcept {
    const bool changed = mail.receive();
    const auto& request = mail.read();
    const auto now = revision.load();
    if (!changed && token == now) return;
    token = now;
    tail = previous;
    fade = ramp = rate / 1000;
    reader = {};
    if (request.serial == now && request.sample.audio) {
        reader.start(request.sample, request.tone, rate);
        reader.scale *= request.tone.level * 0.008;
    }
}
float Preview::next(float gain) noexcept {
    if (reader.age >= reader.length && !fade) {
        volume = 0;
        return previous = 0;
    }
    volume += std::clamp(gain - volume, -0.001f, 0.001f);
    float out = reader.age < reader.length ? std::tanh(reader.next(*mail.read().sample.audio)) * volume : 0;
    if (fade) out = std::lerp(out, tail, float(--fade) / ramp);
    return previous = out;
}
}
