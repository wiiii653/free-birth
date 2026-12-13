#include "SequenceFile.h"
#include "project/AtomicFile.h"
#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include <span>
#include <stdexcept>
#include <tuple>

namespace fb::midi {
namespace {
using Bytes = std::vector<unsigned char>;
using Tick = Groove::Time;
constexpr int ppq = 9600, unit = Clock::ticks;
void require(bool ok) {
    if (!ok) throw std::runtime_error("Invalid or unsupported MIDI file. Use format 0 or 1 with PPQ timing, up to 8 MiB.");
}
struct Reader {
    std::span<const unsigned char> data;
    unsigned get() {
        require(!data.empty());
        const auto n = data.front();
        data = data.subspan(1);
        return n;
    }
    unsigned number(int bytes) {
        unsigned n = 0;
        while (bytes--) n = n * 256 + get();
        return n;
    }
    unsigned delta() {
        unsigned n = 0;
        for (int i = 0; i < 4; ++i) {
            const auto v = get();
            n = n * 128 + (v & 127);
            if (v < 128) return n;
        }
        throw std::runtime_error("Invalid MIDI event length.");
    }
    Reader take(unsigned bytes) {
        require(bytes <= data.size());
        Reader r{data.first(bytes)};
        data = data.subspan(bytes);
        return r;
    }
};
struct Note {
    Tick start, end;
    int note, velocity, row;
};

void parse(Reader r, int track, int channel, std::vector<Note>& notesIn) {
    Tick time = 0;
    int status = 0;
    std::array<int, 2048> held{};
    while (!r.data.empty()) {
        time += r.delta();
        const int first = r.get();
        if (first == 255 || first == 240 || first == 247) {
            status = 0;
            const int type = first == 255 ? int(r.get()) : -1;
            const unsigned size = r.delta();
            r.take(size);
            if (type == 47) {
                require(size == 0 && r.data.empty());
                return;
            }
            continue;
        }
        if (first >= 128) status = first;
        require(status >= 128 && status < 240);
        const int kind = status >> 4;
        const int a = first < 128 ? first : int(r.get());
        const int b = kind == 12 || kind == 13 ? 0 : int(r.get());
        require(a < 128 && b < 128);
        const int ch = status & 15;
        if ((channel && ch + 1 != channel) || (kind != 8 && kind != 9)) continue;
        const int row = rowFor(track, a);
        if (row < 0) continue;
        auto& pending = held[ch * 128 + a];
        if (pending) notesIn[pending - 1].end = time;
        pending = 0;
        if (kind == 9 && b) {
            require(notesIn.size() < 524288);
            notesIn.push_back({time, time, a, b, row});
            pending = int(notesIn.size());
        }
    }
    require(false);
}

void number(Bytes& out, unsigned n, int bytes) {
    while (bytes--) out.push_back(static_cast<unsigned char>(n >> (bytes * 8)));
}
void delta(Bytes& out, unsigned n) {
    for (int shift = 21; shift > 0; shift -= 7)
        if (n >> shift) out.push_back(128 | ((n >> shift) & 127));
    out.push_back(n & 127);
}
void chunk(Bytes& out, Bytes& data, int remaining) {
    delta(data, remaining);
    data.insert(data.end(), {255, 47, 0});
    out.insert(out.end(), {'M','T','r','k'});
    number(out, unsigned(data.size()), 4);
    out.insert(out.end(), data.begin(), data.end());
}
int swung(Tick time, int swing) {
    const auto t = time % (2 * unit);
    const auto scaled = t < unit ? t * swing : Tick(unit) * swing + (t - unit) * (100 - swing);
    return int(time / (2 * unit) * (ppq / 2) + (scaled * (ppq / 2) + 50 * unit) / (100 * unit));
}
Tick straight(Tick t, int division, int swing) {
    const auto pair = t * 2 / division;
    const auto within = (t * 2 % division) * 100;
    const Tick split = Tick(division) * swing;
    const auto offset = within < split ? within * unit / split
            : unit + (within - split) * unit / (division * (100 - swing));
    return pair * (unit * 2) + offset;
}

void emitTrack(Bytes& out, const Project& p, int track, int steps) {
    const auto& c = p.tracks[track];
    const int span = Groove::period(c.resolution);
    const int end = swung(Tick(steps) * unit, p.swing);
    struct Event { int tick, velocity, note; };
    std::vector<Event> events;
    int begin = 0;
    while (begin < (p.song.enabled ? p.song.length : 1)) {
        const int scene = begin;
        const int slot = p.song.enabled ? p.song.scenes[scene].clips[track] : c.selected;
        int offset = 0;
        if (p.song.enabled) {
            for (int i = 0; i < scene; ++i) offset += p.song.scenes[i].steps();
            ++begin;
            while (begin < p.song.length && p.song.scenes[begin].carry && p.song.scenes[begin].clips[track] == slot)
                ++begin;
        } else begin = steps;
        int limit = steps;
        if (p.song.enabled) {
            limit = offset;
            for (int i = scene; i < begin; ++i) limit += p.song.scenes[i].steps();
        }
        if (slot != Scene::rest) {
            const auto& bank = c.banks[slot];
            const Tick stop = Tick(limit) * unit;
            const int rows = c.voicing == Poly::solo ? 1 : int(bank.lanes.size());
            for (int row = 0; row < rows; ++row) {
                int lastOff = -1;
                bool tie = false;
                for (int n = 0; Tick(n) * span < Tick(limit - offset) * unit; ++n) {
                    const auto s = bank.lanes[row][n % bank.length].decide(p.seed, offset + n, track, row);
                    Tick at = Tick(offset) * unit + Tick(n) * span + span * (n ? s.shift : std::max(0, s.shift)) / 100;
                    if (track < 2 && lastOff >= 0)
                        events[lastOff].tick = std::min(events[lastOff].tick, swung(at, p.swing));
                    if (!s.enabled) { tie = false; continue; }
                    const int spacing = span / s.ratchets;
                    for (int hit = 0; hit < s.ratchets && at < stop; ++hit, at += spacing) {
                        const int on = swung(at, p.swing);
                        if (on >= end) continue;
                        const int note = track < 2 ? s.note : notes[row];
                        const int gate = track < 2 ? (s.slide && hit + 1 == s.ratchets ? 100 : s.gate) : 35;
                        const int off = swung(std::min(stop, at + (spacing * gate + 99) / 100), p.swing);
                        if (tie && lastOff >= 0 && events[lastOff].note == note) {
                            events[lastOff].tick = std::max(on + 1, off);
                        } else {
                            events.push_back({on, s.velocity, note});
                            lastOff = int(events.size());
                            events.push_back({std::max(on + 1, off), 0, note});
                        }
                        tie = track < 2 && s.slide && hit + 1 == s.ratchets;
                    }
                }
            }
        }

    }
    std::sort(events.begin(), events.end(), [](auto a, auto b) {
        return std::tie(a.tick, a.velocity, a.note) < std::tie(b.tick, b.velocity, b.note);
    });
    Bytes data;
    const char* names[]{"Acid A", "Acid B", "Kit 808", "Kit 909"};
    const std::string name = names[track];
    data.insert(data.end(), {0, 255, 3, static_cast<unsigned char>(name.size())});
    data.insert(data.end(), name.begin(), name.end());
    int last = 0;
    // A MIDI channel has only one release per pitch. Merge overlapping unisons.
    std::array<int,128> sounding{};
    for (auto e : events) {
        if (c.voicing == Poly::poly) {
            auto& count = sounding[e.note];
            if (e.velocity ? count++ > 0 : --count > 0) continue;
        }
        delta(data, e.tick - last);
        data.push_back(static_cast<unsigned char>((e.velocity ? 144 : 128) + channels[track] - 1));
        data.push_back(static_cast<unsigned char>(e.note));
        data.push_back(static_cast<unsigned char>(e.velocity));
        last = e.tick;
    }
    chunk(out, data, end - last);
}
}

Part importPart(const std::filesystem::path& path, int track, int channel, int firstBar, int length,
                int resolution, int swing, int quantize, bool polyphonic) {
    require(track >= 0 && track < 4 && channel >= 0 && channel <= 16 && length > 0 && length <= 64
            && firstBar >= 1 && firstBar <= 128 && swing >= 50 && swing <= 75 && quantize >= 0 && quantize <= 100);
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    const auto size = in.tellg();
    require(size > 0 && size <= 8 * 1024 * 1024);
    Bytes bytes(static_cast<size_t>(size));
    in.seekg(0);
    require(bool(in.read(reinterpret_cast<char*>(bytes.data()), size)));
    Reader r{bytes};
    require(r.number(4) == 0x4d546864 && r.number(4) == 6);
    const auto type = r.number(2), tracks = r.number(2), division = r.number(2);
    require(type <= 1 && (type || tracks == 1) && tracks && tracks <= 256 && division > 0 && division < 32768);
    std::vector<Note> input;
    for (unsigned i = 0; i < tracks; ++i) {
        require(r.number(4) == 0x4d54726b);
        const auto n = r.number(4);
        parse(r.take(n), track, channel, input);
    }
    require(r.data.empty());
    std::stable_sort(input.begin(), input.end(), [](auto a, auto b) { return a.start < b.start; });
    Part result;
    result.bank.length = length;
    result.bank.lanes.resize(track < 2 ? (polyphonic ? Poly::count : 1) : drums::Machine::laneCount(track == 2 ? drums::Kit::round : drums::Kit::punch));
    const int span = Groove::period(resolution);
    const Tick origin = Tick(firstBar - 1) * 16 * unit;
    for (auto e : input) {
        // Bound conversion before scaling even with maliciously large deltas.
        if (e.start > Tick(136) * 4 * division) continue;
        const Tick start = straight(e.start, division, swing) - origin;
        if (start < 0) continue;
        const auto pos = Placement::nearest(start, span, quantize);
        if (pos.index >= length) continue;
        if (track < 2 && polyphonic) {
            int row = 0;
            while (row < Poly::count && result.bank.lanes[row][pos.index].enabled) ++row;
            if (row == Poly::count) { ++result.collisions; continue; }
            e.row = row;
        }
        auto& s = result.bank.lanes[e.row][pos.index];
        if (s.enabled) ++result.collisions;
        else ++result.hits;
        const auto duration = straight(std::min<Tick>(e.end, Tick(137) * 4 * division), division, swing) - origin - start;
        const int gate = duration && track < 2 ? std::clamp(int((duration * 100 + span / 2) / span), 1, 100) : 60;
        s = {track < 2 ? e.note : 36, e.velocity, gate, true};
        s.shift = pos.shift;
        if (track < 2) {
            auto* previous = &s;
            for (int i = 1; i + pos.index < length && duration > i * span + 1; ++i) {
                previous->slide = true;
                auto& tie = result.bank.lanes[e.row][pos.index + i];
                tie = s;
                tie.slide = false;
                tie.gate = std::clamp(int(((duration - i * span) * 100 + span / 2) / span), 1, 100);
                previous = &tie;
            }
        }
    }
    if (!result.hits) throw std::runtime_error("No playable notes here. Check the channel, first bar and selected instrument.");
    return result;
}

void exportSequence(const std::filesystem::path& path, const Project& p, int bars) {
    const int steps = p.song.enabled ? p.song.steps() : 16 * std::clamp(bars, 1, 128);
    Bytes file{'M','T','h','d',0,0,0,6,0,1,0,5};
    number(file, ppq, 2);
    Bytes tempo{0,255,81,3};
    number(tempo, (60000000 + p.tempo / 2) / p.tempo, 3);
    chunk(file, tempo, swung(Tick(steps) * unit, p.swing));
    for (int i = 0; i < 4; ++i) emitTrack(file, p, i, steps);
    AtomicFile output(path);
    output.write(file.data(), file.size());
    output.commit(false);
}
}
