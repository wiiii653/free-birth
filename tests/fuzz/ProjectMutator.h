#pragma once
#include <cstdint>
#include <cstring>
#include <iterator>
#include <limits>
#include <random>
#include <string>
#include <utility>
#include <nlohmann/json.hpp>

namespace fbfuzz_project {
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

inline Json mutatedScalar(const Json& old, std::mt19937& rng) {
    if ((rng() % 100) < 10) return randomScalar(rng);
    if (old.is_boolean()) return !old.get<bool>();
    if (old.is_number_unsigned()) {
        const auto value = old.get<std::uint64_t>();
        if (value == 0) return std::uint64_t(1);
        if ((rng() & 1u) != 0) return std::uint64_t(value + 1);
        return std::uint64_t(value - 1);
    }
    if (old.is_number_integer()) {
        const auto value = old.get<std::int64_t>();
        if (value == 0) return std::int64_t(1);
        if (value == std::numeric_limits<std::int64_t>::max()) return value - 1;
        if (value == std::numeric_limits<std::int64_t>::min()) return value + 1;
        return std::int64_t(value + ((rng() & 1u) != 0 ? 1 : -1));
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

inline bool mutateJson(Json& node, std::mt19937& rng, int depth);

inline bool mutateObject(Json& node, std::mt19937& rng, int depth) {
    const unsigned roll = rng() % 100;
    if (node.empty()) {
        if (roll < 70) node["key"] = randomScalar(rng);
        else node = randomScalar(rng);
        return true;
    }
    auto pick = [&]() {
        auto it = node.begin();
        std::advance(it, pickIndex(rng, node.size()));
        if (it.key() == "schemaVersion" && node.size() > 1 && (rng() % 20) != 0) {
            ++it;
            if (it == node.end()) it = node.begin();
        }
        return it;
    };
    if (roll < 6) {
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
    if (roll < 98 || depth < 3) {
        auto it = pick();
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
    if (roll < 6) {
        const auto index = size_t(pickIndex(rng, node.size()));
        switch (rng() % 8) {
            case 0:
            case 1: {
                const auto other = size_t(pickIndex(rng, node.size()));
                std::swap(node[index], node[other]);
                break;
            }
            case 2:
                if (node.size() < 2048) {
                    auto value = node[index];
                    node.push_back(std::move(value));
                } else {
                    node[index] = randomScalar(rng);
                }
                break;
            case 3:
                if (node.size() < 2048) {
                    const auto at = size_t(pickIndex(rng, node.size() + 1));
                    auto value = node[index];
                    node.insert(node.begin() + std::ptrdiff_t(at), std::move(value));
                } else {
                    node[index] = randomScalar(rng);
                }
                break;
            case 4:
                if (node.size() > 1) node.erase(node.begin() + std::ptrdiff_t(index));
                else node[index] = randomScalar(rng);
                break;
            case 5:
                node[index] = randomScalar(rng);
                break;
            case 6:
                if (node.size() < 2048) node.push_back(randomScalar(rng));
                else node[index] = randomScalar(rng);
                break;
            default:
                node = randomScalar(rng);
                break;
        }
        return true;
    }
    if (roll < 98 || depth < 3) {
        const auto index = size_t(pickIndex(rng, node.size()));
        return mutateJson(node[index], rng, depth + 1);
    }
    node = randomScalar(rng);
    return true;
}

inline bool mutateJson(Json& node, std::mt19937& rng, int depth) {
    if (depth > 10) {
        node = randomScalar(rng);
        return true;
    }
    if (node.is_object()) return mutateObject(node, rng, depth);
    if (node.is_array()) return mutateArray(node, rng, depth);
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

#ifdef FREEBIRTH_FUZZ
#include <array>
#include <cstdlib>
#include <filesystem>
#include <fstream>

extern "C" size_t LLVMFuzzerMutate(uint8_t* data, size_t size, size_t maxSize);

inline const fbfuzz_project::Json& cachedFixture(int schema) {
    static std::array<fbfuzz_project::Json, 9> fixtures;
    static std::array<bool, 9> loaded{};
    static constexpr const char* names[]{
        "", "schema1.fbproj", "schema2.fbproj", "schema3.fbproj", "schema4.fbproj",
        "schema5.fbproj", "schema6.fbproj", "schema7.fbproj", "schema8.fbproj"};
    if (!loaded[size_t(schema)]) {
        const auto path = std::filesystem::path(FREEBIRTH_FIXTURE_DIR) / names[schema];
        std::ifstream input(path, std::ios::binary);
        const std::string bytes{std::istreambuf_iterator<char>(input),
                                std::istreambuf_iterator<char>()};
        fixtures[size_t(schema)] = fbfuzz_project::Json::parse(bytes);
        loaded[size_t(schema)] = true;
    }
    return fixtures[size_t(schema)];
}

inline int schemaFromDocument(const fbfuzz_project::Json& document) {
    if (!document.is_object()) return 0;
    const auto version = document.find("schemaVersion");
    if (version == document.end()) return 0;
    if (version->is_number_unsigned()) {
        const auto value = version->get<std::uint64_t>();
        return value >= 1 && value <= 8 ? int(value) : 0;
    }
    if (version->is_number_integer()) {
        const auto value = version->get<std::int64_t>();
        return value >= 1 && value <= 8 ? int(value) : 0;
    }
    return 0;
}

inline int configuredSchema() {
    const char* value = std::getenv("FB_FUZZ_SCHEMA");
    if (!value || !*value) return 0;
    char* end = nullptr;
    const long number = std::strtol(value, &end, 10);
    return end != value && number >= 1 && number <= 8 ? int(number) : 0;
}

inline size_t fbfuzzProjectJsonMutator(uint8_t* data, size_t size, size_t maxSize, unsigned seed) {
    std::mt19937 rng(seed);
    if (!size || (rng() % 8) == 0 || maxSize < 2 || !fbfuzz_project::depthOkay(data, size))
        return LLVMFuzzerMutate(data, size, maxSize);
    auto emit = [&](fbfuzz_project::Json& document) -> size_t {
        fbfuzz_project::mutateJson(document, rng, 0);
        const auto parsed = document.dump();
        if (parsed.empty() || parsed.size() > maxSize) return 0;
        std::memcpy(data, parsed.data(), parsed.size());
        if ((rng() % 8) == 0)
            return LLVMFuzzerMutate(data, parsed.size(), maxSize);
        return parsed.size();
    };
    try {
        auto document = fbfuzz_project::Json::parse(data, data + size, nullptr, false);
        if (document.is_discarded()) {
            // Invalid JSON is part of the input space, but half of its
            // mutations restart from the schema's valid fixture so accepted
            // documents keep being explored as well.
            if ((rng() % 2) == 0) {
                const int schema = configuredSchema();
                if (schema) {
                    auto fresh = cachedFixture(schema);
                    if (const auto written = emit(fresh); written) return written;
                }
            }
            return LLVMFuzzerMutate(data, size, maxSize);
        }
        if ((rng() % 2) == 0) {
            const int schema = schemaFromDocument(document);
            if (schema) document = cachedFixture(schema);
        }
        if (const auto written = emit(document); written) return written;
        return LLVMFuzzerMutate(data, size, maxSize);
    } catch (...) {
        return LLVMFuzzerMutate(data, size, maxSize);
    }
}

extern "C" size_t LLVMFuzzerCustomMutator(uint8_t* data, size_t size, size_t maxSize, unsigned seed) {
    return fbfuzzProjectJsonMutator(data, size, maxSize, seed);
}
#endif
