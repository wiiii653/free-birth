#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <limits>
#include <random>
#include <string>
#include <utility>
#include <vector>
#include <nlohmann/json.hpp>

namespace fbfuzz {
using Json = nlohmann::json;

struct LimitRange {
    int low, high;
};

// Limits checked by Project.cpp, Migrate.cpp, the kit reader and the routing
// reader. Boundaries are derived as low-1, low, high and high+1.
inline constexpr LimitRange limitRanges[]{
    {1, 8},       // schemaVersion
    {40, 300},    // tempo
    {-60, -12},   // master gain
    {-60, 6},     // track gain
    {50, 75},     // swing
    {1, 99999},   // seed
    {1, 4},       // effect division, step ratchets
    {0, 100},     // many percentage and level controls
    {-12, 12},    // tone steps, step shift, hi/mid/low tone
    {0, 85},      // delay feedback
    {0, 5},       // Crunch rate (6 entries)
    {0, 24},      // Crunch push (dB)
    {-99, -99},   // automation manual sentinel
    {0, 30},      // bus dirt gain
    {1, 50},      // bus chorus rate
    {-48, 0},     // bus threshold
    {1, 20},      // bus ratio
    {1, 100},     // gate, bus attack
    {10, 800},    // bus release
    {0, 12},      // bus makeup
    {0, 2},       // bus curve, synth voicing
    {40, 10000},  // acid cutoff
    {20, 1200},   // acid decay
    {5, 400},     // acid slide
    {-100, 100},  // acid tune, pan
    {0, 1},       // acid square, project sample kit
    {-50, 50},    // acid detune
    {15, 85},     // acid pulse width
    {1, 120},     // acid LFO rate
    {20, 200},    // drum tone decay
    {0, 90},      // drum tone trim
    {1, 1},       // kit version
    {0, 0},       // kit-only sample kit index
    {0, 12},      // project sample row (13-row kit), sample gain high side
    {0, 10},      // project sample row (11-row kit)
    {-36, 12},    // sample gain
    {0, 9999},    // sample start
    {1, 10000},   // sample end (start 0)
    {1, 500},     // sample attack
    {1, 1000},    // sample fade
    {-1, 2047},   // MIDI mapping key
    {0, 15},      // schema 8 selected bank, routing tracks
    {-1, 15},     // schema 8 scene clip
    {0, 4},       // older scene clip
    {1, 8},       // scene bars
    {0, 128},     // scene duration
    {0, 3},       // pattern resolution, older selected bank
    {1, 64},      // pattern bank length, schema 8 song length
    {1, 16},      // older song length
    {24, 84},     // step note
    {1, 127},     // step velocity
    {-1, 100},    // step locks
    {1, 16},      // routing channel
    {-40, 100},   // routing offset
};

// Standard array sizes in project, kit and routing files. Mutations target one
// below and one above these counts.
inline constexpr int expectedArrayCounts[]{
    0, 1, 2, 4, 5, 6, 7, 8, 10, 11, 12, 13, 15, 16, 26, 32, 64,
};

inline int pickIndex(std::mt19937& rng, size_t count) {
    return int(rng() % unsigned(count));
}

inline Json randomString(std::mt19937& rng) {
    switch (rng() % 8) {
        case 0: return std::string();
        case 1: return std::string("x");
        case 2: return std::string("Natterjack");
        case 3: return std::string("../escape");
        case 4: return std::string("line\nbreak");
        case 5: return std::string("\xC3\xA9\xF0\x9F\x8E\xB9");
        case 6: return std::string(24, 'a');
        default: return std::string(96, 'z');
    }
}

inline Json randomLimitValue(std::mt19937& rng) {
    const auto& range = limitRanges[pickIndex(rng, std::size(limitRanges))];
    switch (rng() % 4) {
        case 0: return range.low - 1;
        case 1: return range.low;
        case 2: return range.high;
        default: return range.high + 1;
    }
}

inline Json randomScalar(std::mt19937& rng) {
    switch (rng() % 10) {
        case 0: return nullptr;
        case 1: return (rng() & 1u) != 0;
        case 2: {
            if ((rng() & 1u) != 0) return randomLimitValue(rng);
            static constexpr int values[]{-1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 15,
                                          16, 20, 24, 36, 40, 50, 60, 64, 75, 100, 127,
                                          128, 200, 255, 299, 300, 9999, 10000, 32767,
                                          65536, 2047, 2048};
            return values[pickIndex(rng, std::size(values))];
        }
        case 3: return std::uint64_t(rng() % 3 ? rng() : ~std::uint64_t(0));
        case 4: return std::int64_t(1) << (rng() % 63);
        case 5: return double(int(rng() % 401) - 200) / (rng() % 3 ? 1.0 : 2.0);
        case 6: [[fallthrough]];
        case 7: return randomString(rng);
        case 8: return Json::array();
        default: return Json::object();
    }
}

inline Json nearLimitValue(int old, std::mt19937& rng) {
    std::vector<int> candidates;
    candidates.reserve(std::size(limitRanges) * 2 + 16);
    for (const auto& range : limitRanges) {
        const bool endpoint = old == range.low || old == range.high;
        const bool inside = old >= range.low && old <= range.high;
        const bool adjacent = old == range.low - 1 || old == range.high + 1;
        if (!endpoint && !inside && !adjacent) continue;
        const int repeats = endpoint ? 3 : 1;
        for (int rep = 0; rep < repeats; ++rep) {
            candidates.push_back(range.low - 1);
            candidates.push_back(range.low);
            candidates.push_back(range.high);
            candidates.push_back(range.high + 1);
        }
    }
    if (candidates.empty()) return randomLimitValue(rng);
    return candidates[size_t(rng() % candidates.size())];
}

inline Json mutatedInt(int old, std::mt19937& rng) {
    const unsigned roll = rng() % 100;
    if (roll < 50) return nearLimitValue(old, rng);
    if (roll < 75) return randomLimitValue(rng);
    if (roll < 90) {
        if (old == std::numeric_limits<int>::max()) return old - 1;
        if (old == std::numeric_limits<int>::min()) return old + 1;
        return old + ((rng() & 1u) != 0 ? 1 : -1);
    }
    return randomScalar(rng);
}

inline Json mutatedScalar(const Json& old, std::mt19937& rng) {
    if (old.is_boolean()) return !old.get<bool>();
    if (old.is_number_unsigned()) {
        const auto value = old.get<std::uint64_t>();
        if (value > std::uint64_t(std::numeric_limits<int>::max())) {
            if ((rng() % 5) == 0) return randomLimitValue(rng);
            if (value == std::numeric_limits<std::uint64_t>::max()) return value - 1;
            return std::uint64_t(value + ((rng() & 1u) != 0 ? 1 : -1));
        }
        return mutatedInt(int(value), rng);
    }
    if (old.is_number_integer()) {
        const auto value = old.get<std::int64_t>();
        if (value < std::numeric_limits<int>::min() || value > std::numeric_limits<int>::max()) {
            if ((rng() % 5) == 0) return randomLimitValue(rng);
            if (value == std::numeric_limits<std::int64_t>::max()) return value - 1;
            if (value == std::numeric_limits<std::int64_t>::min()) return value + 1;
            return value + ((rng() & 1u) != 0 ? 1 : -1);
        }
        return mutatedInt(int(value), rng);
    }
    if (old.is_number_float()) {
        const auto value = old.get<double>();
        return value + ((rng() & 1u) != 0 ? 0.5 : -0.5);
    }
    if (old.is_string()) {
        auto text = old.get<std::string>();
        switch (rng() % 5) {
            case 0:
                if (!text.empty()) text[size_t(rng() % text.size())] = char('a' + int(rng() % 26));
                else text = "a";
                break;
            case 1:
                if (text.size() < 200) text.push_back(char('a' + int(rng() % 26)));
                else text.pop_back();
                break;
            case 2:
                if (!text.empty()) text.erase(size_t(rng() % text.size()), 1);
                else text = "a";
                break;
            case 3:
                if (text.size() < 200) {
                    const auto at = size_t(rng() % (text.size() + 1));
                    text.insert(at, 1, char('0' + int(rng() % 10)));
                }
                break;
            default:
                if (!text.empty()) text[0] = char('A' + int(rng() % 26));
                else text = "A";
                break;
        }
        return text;
    }
    return randomScalar(rng);
}

struct MutatorProfile {
    int objectEditPercent = 6;
    int arrayEditPercent = 20;
    int objectFallbackDepth = 3;
    int arrayFallbackDepth = 3;
    int maxDepth = 10;
    bool protectSchemaVersion = false;
};

inline bool mutateJson(Json& node, std::mt19937& rng, int depth, const MutatorProfile& profile);

inline bool mutateObject(Json& node, std::mt19937& rng, int depth,
                         const MutatorProfile& profile) {
    const unsigned roll = rng() % 100;
    if (node.empty()) {
        if (roll < 70) node["key"] = randomScalar(rng);
        else node = randomScalar(rng);
        return true;
    }
    auto pick = [&]() {
        auto it = node.begin();
        std::advance(it, pickIndex(rng, node.size()));
        if (profile.protectSchemaVersion && it.key() == "schemaVersion" && node.size() > 1
            && (rng() % 20) != 0) {
            ++it;
            if (it == node.end()) it = node.begin();
        }
        return it;
    };
    if (roll < unsigned(profile.objectEditPercent)) {
        auto it = pick();
        switch (rng() % 5) {
            case 0:
                if (node.size() > 1) node.erase(it);
                else it.value() = randomScalar(rng);
                break;
            case 1: {
                auto key = it.key();
                key += "x";
                while (node.contains(key)) key += "_";
                if (node.size() < 1024) {
                    auto value = it.value();
                    node[key] = std::move(value);
                } else {
                    it.value() = randomScalar(rng);
                }
                break;
            }
            case 2:
                it.value() = randomScalar(rng);
                break;
            case 3: {
                auto other = pick();
                std::swap(it.value(), other.value());
                break;
            }
            default: {
                auto key = it.key();
                auto renamed = key + ((rng() & 1u) ? "x" : "_");
                if (!node.contains(renamed)) {
                    auto value = std::move(it.value());
                    node.erase(it);
                    node[renamed] = std::move(value);
                } else {
                    it.value() = randomScalar(rng);
                }
                break;
            }
        }
        return true;
    }
    if (roll < 96 || depth < profile.objectFallbackDepth) {
        auto it = pick();
        return mutateJson(it.value(), rng, depth + 1, profile);
    }
    node = randomScalar(rng);
    return true;
}

inline void resizeArray(Json& node, int target, std::mt19937& rng) {
    while (int(node.size()) > target) node.erase(node.size() - 1);
    while (int(node.size()) < target) {
        if (!node.empty()) {
            auto value = node[size_t(pickIndex(rng, node.size()))];
            node.push_back(std::move(value));
        } else {
            node.push_back(randomScalar(rng));
        }
    }
}

inline void mutateArrayBoundary(Json& node, std::mt19937& rng) {
    int expected = expectedArrayCounts[pickIndex(rng, std::size(expectedArrayCounts))];
    if ((rng() % 100) < 60) {
        int bestDistance = std::numeric_limits<int>::max();
        for (const int value : expectedArrayCounts) {
            const int distance = std::abs(value - int(node.size()));
            if (distance < bestDistance) {
                bestDistance = distance;
                expected = value;
            }
        }
    }
    int target = expected + ((rng() & 1u) != 0 ? 1 : -1);
    if (target < 0) target = expected + 1;
    resizeArray(node, target, rng);
}

inline bool mutateArray(Json& node, std::mt19937& rng, int depth,
                        const MutatorProfile& profile) {
    const unsigned roll = rng() % 100;
    if (node.empty()) {
        if (roll < 70) node.push_back(randomScalar(rng));
        else node = randomScalar(rng);
        return true;
    }
    if (roll < unsigned(profile.arrayEditPercent)) {
        const auto index = size_t(pickIndex(rng, node.size()));
        switch (rng() % 8) {
            case 0:
            case 1:
                mutateArrayBoundary(node, rng);
                break;
            case 2: {
                const auto other = size_t(pickIndex(rng, node.size()));
                std::swap(node[index], node[other]);
                break;
            }
            case 3:
                if (node.size() < 2048) {
                    auto value = node[index];
                    node.push_back(std::move(value));
                } else {
                    node[index] = randomScalar(rng);
                }
                break;
            case 4:
                if (node.size() < 2048) {
                    const auto at = size_t(pickIndex(rng, node.size() + 1));
                    auto value = node[index];
                    node.insert(node.begin() + std::ptrdiff_t(at), std::move(value));
                } else {
                    node[index] = randomScalar(rng);
                }
                break;
            case 5:
                if (node.size() > 1) node.erase(node.begin() + std::ptrdiff_t(index));
                else node[index] = randomScalar(rng);
                break;
            case 6:
                node[index] = randomScalar(rng);
                break;
            default:
                node = randomScalar(rng);
                break;
        }
        return true;
    }
    if (roll < 96 || depth < profile.arrayFallbackDepth) {
        const auto index = size_t(pickIndex(rng, node.size()));
        return mutateJson(node[index], rng, depth + 1, profile);
    }
    node = randomScalar(rng);
    return true;
}

inline bool mutateJson(Json& node, std::mt19937& rng, int depth, const MutatorProfile& profile) {
    if (depth > profile.maxDepth) {
        node = randomScalar(rng);
        return true;
    }
    if (node.is_object()) return mutateObject(node, rng, depth, profile);
    if (node.is_array()) return mutateArray(node, rng, depth, profile);
    node = mutatedScalar(node, rng);
    return true;
}

inline bool depthOkay(const uint8_t* data, size_t count, int limit = 24) noexcept {
    int depth = 0;
    bool inString = false, escaped = false;
    for (size_t i = 0; i < count; ++i) {
        const char c = char(data[i]);
        if (inString) {
            if (escaped) escaped = false;
            else if (c == '\\') escaped = true;
            else if (c == '"') inString = false;
            continue;
        }
        if (c == '"') inString = true;
        else if (c == '{' || c == '[') {
            if (++depth > limit) return false;
        } else if (c == '}' || c == ']') {
            if (depth > 0) --depth;
        }
    }
    return true;
}
}

#if defined(NATTERJACK_FUZZ) && !defined(FB_FUZZ_PROJECT_MUTATOR)
extern "C" size_t LLVMFuzzerMutate(uint8_t* data, size_t size, size_t maxSize);

inline size_t fbfuzzJsonMutator(uint8_t* data, size_t size, size_t maxSize, unsigned seed) {
    std::mt19937 rng(seed);
    if (!size || (rng() % 4) == 0 || maxSize < 2 || !fbfuzz::depthOkay(data, size))
        return LLVMFuzzerMutate(data, size, maxSize);
    try {
        auto document = fbfuzz::Json::parse(data, data + size, nullptr, false);
        if (document.is_discarded())
            return LLVMFuzzerMutate(data, size, maxSize);
        const fbfuzz::MutatorProfile profile{25, 40, 6, 6, 12, false};
        fbfuzz::mutateJson(document, rng, 0, profile);
        const auto parsed = document.dump();
        if (parsed.size() > maxSize)
            return LLVMFuzzerMutate(data, size, maxSize);
        std::memcpy(data, parsed.data(), parsed.size());
        if ((rng() % 8) == 0)
            return LLVMFuzzerMutate(data, parsed.size(), maxSize);
        return parsed.size();
    } catch (...) {
        return LLVMFuzzerMutate(data, size, maxSize);
    }
}

extern "C" size_t LLVMFuzzerCustomMutator(uint8_t* data, size_t size, size_t maxSize, unsigned seed) {
    return fbfuzzJsonMutator(data, size, maxSize, seed);
}
#endif
