#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace fb::drums {
// Single producer and single consumer. Only the producer assigns or destroys slots.
// The middle slot is either spare (0..2) or waiting for the reader (4..6).
template<class T> class Exchange {
    std::array<T, 3> slots{};
    std::atomic<int> middle{1};
    int back = 2, front = 0;
public:
    void publish(const T& value) {
        slots[back] = value;
        back = middle.exchange(back | 4) & 3;
    }
    bool receive() noexcept {
        if (!(middle.load() & 4)) return false;
        front = middle.exchange(front) & 3;
        return true;
    }
    const T& read() const noexcept { return slots[front]; }
};

struct Audio {
    int rate;
    std::vector<float> pcm;
    float peak;
    std::uint64_t id;
};
struct Sample {
    std::shared_ptr<const Audio> audio;
    std::string name;
    std::uint64_t id = 0;
    int start = 0, end = 10000, attack = 1, fade = 5, gain = 0;
    bool normalize = false;
    bool assigned() const { return id != 0; }
    bool missing() const { return assigned() && !audio; }
    bool operator==(const Sample& b) const {
        return id == b.id && missing() == b.missing() && name == b.name && start == b.start
            && end == b.end && attack == b.attack && fade == b.fade && gain == b.gain && normalize == b.normalize;
    }
    static Sample create(std::string, int, std::vector<float>);
    static Sample load(const std::filesystem::path&);
    void collect(const std::filesystem::path& directory) const;
    static std::string filename(std::uint64_t);
};
struct Tone {
    int pitch = 0, decay = 100, level = 80, trim = 0;
    bool reverse = false;
    bool operator==(const Tone&) const = default;
};
struct Reader {
    int age = 0, length = 0, first = 0, last = 0;
    double position = 0, speed = 0, scale = 0, rise = 0, release = 0, decay = 0;
    void start(const Sample&, Tone, int rate) noexcept;
    float next(const Audio&) noexcept;
};

struct Listen {
    Sample sample;
    Tone tone;
    unsigned serial = 0;
};
class Preview {
    Exchange<Listen> mail;
    Reader reader;
    unsigned token = 0;
    std::atomic<unsigned> revision{0};
    float previous = 0, tail = 0, volume = 0;
    int fade = 0, ramp = 1;
public:
    void play(const Sample& s, Tone tone = {}) { mail.publish({s, tone, ++revision}); }
    void stop() noexcept { ++revision; }
    void reset() noexcept { reader = {}; previous = tail = volume = 0; fade = 0; }
    void block(int rate) noexcept;
    float next(float gain) noexcept;
};
}
