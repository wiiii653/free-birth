#pragma once
#include <cstdint>
#include <cstdio>
#include <filesystem>

namespace fb {
class AtomicFile {
public:
    explicit AtomicFile(const std::filesystem::path&);
    ~AtomicFile();
    AtomicFile(const AtomicFile&) = delete;
    AtomicFile& operator=(const AtomicFile&) = delete;
    void write(const void*, size_t);
    void patch(std::uint64_t offset, const void*, size_t);
    void commit(bool backup);
private:
    std::filesystem::path destination, temporary;
    std::FILE* stream = nullptr;
};
}
