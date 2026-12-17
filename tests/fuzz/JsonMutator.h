#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <random>
#include <string>
#include <utility>
#include <nlohmann/json.hpp>

namespace fbfuzz {
using Json = nlohmann::json;

inline int pickIndex(std::mt19937& rng, size_t count) {
    return int(rng() % unsigned(count));
}

inline Json randomString(std::mt19937& rng) {
    switch (rng() % 8) {
        case 0: return std::string();
        case 1: return std::string("x");
        case 2: return std::string("FreeBirth");
        case 3: return std::string("../escape");
        case 4: return std::string("line\nbreak");
        case 5: return std::string("\xC3\xA9\xF0\x9F\x8E\xB9");
        case 6: return std::string(24, 'a');
        default: return std::string(96, 'z');
    }
}

inline Json randomScalar(std::mt19937& rng) {
    switch (rng() % 10) {
        case 0: return nullptr;
        case 1: return (rng() & 1u) != 0;
        case 2: {
            static constexpr int values[]{-1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 12, 15,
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

inline bool mutateJson(Json& node, std::mt19937& rng, int depth);

inline bool mutateObject(Json& node, std::mt19937& rng, int depth) {
    const unsigned roll = rng() % 100;
    if (node.empty()) {
        if (roll < 70) node["key"] = randomScalar(rng);
        else node = randomScalar(rng);
        return true;
    }
    if (roll < 25) {
        auto it = node.begin();
        std::advance(it, pickIndex(rng, node.size()));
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
                auto other = node.begin();
                std::advance(other, pickIndex(rng, node.size()));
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
    if (roll < 90 || depth < 6) {
        auto it = node.begin();
        std::advance(it, pickIndex(rng, node.size()));
        return mutateJson(it.value(), rng, depth + 1);
    }
    node = randomScalar(rng);
    return true;
}

inline bool mutateArray(Json& node, std::mt19937& rng, int depth) {
    const unsigned roll = rng() % 100;
    if (node.empty()) {
        if (roll < 70) node.push_back(randomScalar(rng));
        else node = randomScalar(rng);
        return true;
    }
    if (roll < 40) {
        const auto index = size_t(pickIndex(rng, node.size()));
        switch (rng() % 6) {
            case 0:
                if (node.size() > 1) node.erase(node.begin() + std::ptrdiff_t(index));
                else node[index] = randomScalar(rng);
                break;
            case 1:
                if (node.size() < 2048) {
                    auto value = node[index];
                    node.push_back(std::move(value));
                } else {
                    node[index] = randomScalar(rng);
                }
                break;
            case 2: {
                const auto other = size_t(pickIndex(rng, node.size()));
                std::swap(node[index], node[other]);
                break;
            }
            case 3:
                node[index] = randomScalar(rng);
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
            default:
                node = randomScalar(rng);
                break;
        }
        return true;
    }
    if (roll < 90 || depth < 6) {
        const auto index = size_t(pickIndex(rng, node.size()));
        return mutateJson(node[index], rng, depth + 1);
    }
    node = randomScalar(rng);
    return true;
}

inline bool mutateJson(Json& node, std::mt19937& rng, int depth) {
    if (depth > 12) {
        node = randomScalar(rng);
        return true;
    }
    if (node.is_object()) return mutateObject(node, rng, depth);
    if (node.is_array()) return mutateArray(node, rng, depth);
    node = randomScalar(rng);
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

#ifdef FREEBIRTH_FUZZ
extern "C" size_t LLVMFuzzerMutate(uint8_t* data, size_t size, size_t maxSize);

inline size_t fbfuzzJsonMutator(uint8_t* data, size_t size, size_t maxSize, unsigned seed) {
    std::mt19937 rng(seed);
    if (!size || (rng() % 4) == 0 || maxSize < 2 || !fbfuzz::depthOkay(data, size))
        return LLVMFuzzerMutate(data, size, maxSize);
    try {
        auto document = fbfuzz::Json::parse(data, data + size, nullptr, false);
        if (document.is_discarded())
            return LLVMFuzzerMutate(data, size, maxSize);
        fbfuzz::mutateJson(document, rng, 0);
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
