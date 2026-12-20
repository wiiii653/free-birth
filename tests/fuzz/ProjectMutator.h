#pragma once
#define FB_FUZZ_PROJECT_MUTATOR 1
#include "JsonMutator.h"
#undef FB_FUZZ_PROJECT_MUTATOR

#ifdef NATTERJACK_FUZZ
#include <array>
#include <cstdlib>
#include <filesystem>
#include <fstream>

extern "C" size_t LLVMFuzzerMutate(uint8_t* data, size_t size, size_t maxSize);

inline const fbfuzz::Json& cachedFixture(int schema, unsigned variant) {
    static std::array<std::array<fbfuzz::Json, 2>, 10> fixtures;
    static std::array<std::array<bool, 2>, 10> loaded{};
    static constexpr const char* names[]{
        "", "schema1.fbproj", "schema2.fbproj", "schema3.fbproj", "schema4.fbproj",
        "schema5.fbproj", "schema6.fbproj", "schema7.fbproj", "schema8.fbproj",
        "schema9.fbproj"};
    const int slot = schema == 9 && (variant & 1u) ? 1 : 0;
    if (!loaded[size_t(schema)][size_t(slot)]) {
        const char* name = slot ? "schema9-chip.fbproj" : names[schema];
        const auto path = std::filesystem::path(NATTERJACK_FIXTURE_DIR) / name;
        std::ifstream input(path, std::ios::binary);
        const std::string bytes{std::istreambuf_iterator<char>(input),
                                std::istreambuf_iterator<char>()};
        fixtures[size_t(schema)][size_t(slot)] = fbfuzz::Json::parse(bytes);
        loaded[size_t(schema)][size_t(slot)] = true;
    }
    return fixtures[size_t(schema)][size_t(slot)];
}

inline int schemaFromDocument(const fbfuzz::Json& document) {
    if (!document.is_object()) return 0;
    const auto version = document.find("schemaVersion");
    if (version == document.end()) return 0;
    if (version->is_number_unsigned()) {
        const auto value = version->get<std::uint64_t>();
        return value >= 1 && value <= 9 ? int(value) : 0;
    }
    if (version->is_number_integer()) {
        const auto value = version->get<std::int64_t>();
        return value >= 1 && value <= 9 ? int(value) : 0;
    }
    return 0;
}

inline int configuredSchema() {
    const char* value = std::getenv("FB_FUZZ_SCHEMA");
    if (!value || !*value) return 0;
    char* end = nullptr;
    const long number = std::strtol(value, &end, 10);
    return end != value && number >= 1 && number <= 9 ? int(number) : 0;
}

inline size_t fbfuzzProjectJsonMutator(uint8_t* data, size_t size, size_t maxSize, unsigned seed) {
    std::mt19937 rng(seed);
    if (!size || (rng() % 8) == 0 || maxSize < 2 || !fbfuzz::depthOkay(data, size))
        return LLVMFuzzerMutate(data, size, maxSize);
    const fbfuzz::MutatorProfile profile{6, 20, 3, 3, 10, true};
    auto emit = [&](fbfuzz::Json& document) -> size_t {
        fbfuzz::mutateJson(document, rng, 0, profile);
        const auto parsed = document.dump();
        if (parsed.empty() || parsed.size() > maxSize) return 0;
        std::memcpy(data, parsed.data(), parsed.size());
        if ((rng() % 8) == 0)
            return LLVMFuzzerMutate(data, parsed.size(), maxSize);
        return parsed.size();
    };
    try {
        auto document = fbfuzz::Json::parse(data, data + size, nullptr, false);
        if (document.is_discarded()) {
            // Invalid JSON is part of the input space, but half of its
            // mutations restart from the schema's valid fixture so accepted
            // documents keep being explored as well.
            if ((rng() % 2) == 0) {
                const int schema = configuredSchema();
                if (schema) {
                    auto fresh = cachedFixture(schema, rng());
                    if (const auto written = emit(fresh); written) return written;
                }
            }
            return LLVMFuzzerMutate(data, size, maxSize);
        }
        if ((rng() % 2) == 0) {
            const int schema = schemaFromDocument(document);
            if (schema) document = cachedFixture(schema, rng());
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
