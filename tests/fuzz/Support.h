#pragma once
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>
#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

namespace fbfuzz {
namespace fs = std::filesystem;

inline int processId() {
#ifdef _WIN32
    return _getpid();
#else
    return int(getpid());
#endif
}

inline fs::path privateDirectory(const char* target) {
    std::error_code error;
    const auto name = std::string("natterjack-fuzz-") + target + "-" + std::to_string(processId());
#ifdef __linux__
    if (fs::is_directory("/dev/shm", error)) {
        const auto candidate = fs::path("/dev/shm") / name;
        fs::remove_all(candidate, error);
        if (fs::create_directories(candidate, error) || fs::is_directory(candidate, error)) {
            fs::permissions(candidate, fs::perms::owner_all, fs::perm_options::replace, error);
            return candidate;
        }
    }
#endif
    error.clear();
    auto base = fs::temp_directory_path(error);
    if (error || base.empty()) base = ".";
    const auto root = base / name;
    fs::remove_all(root, error);
    if (!fs::create_directories(root, error) && !fs::is_directory(root, error))
        throw std::runtime_error("Cannot create a fuzz temporary directory.");
    fs::permissions(root, fs::perms::owner_all, fs::perm_options::replace, error);
    return root;
}

inline void installFixtureSamples(const fs::path& root) {
    const auto source = fs::path(NATTERJACK_FIXTURE_DIR) / "FreeBirth Samples";
    const auto target = root / "FreeBirth Samples";
    std::error_code error;
    fs::create_directories(target, error);
    for (const auto& entry : fs::directory_iterator(source)) {
        if (entry.is_regular_file() && entry.path().extension() == ".wav")
            fs::copy_file(entry.path(), target / entry.path().filename(),
                          fs::copy_options::overwrite_existing);
    }
}

inline void writeFile(const fs::path& path, const uint8_t* data, size_t count) {
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    if (!output) throw std::runtime_error("Cannot create a fuzz input file.");
    if (count) output.write(reinterpret_cast<const char*>(data), std::streamsize(count));
    if (!output) throw std::runtime_error("Cannot write a fuzz input file.");
}

inline std::vector<uint8_t> readFile(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("Cannot read a fuzz result file.");
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

inline void removeFile(const fs::path& path) {
    std::error_code error;
    fs::remove(path, error);
}

inline void removeDocument(const fs::path& path) {
    removeFile(path);
    auto backup = path;
    backup += ".bak";
    removeFile(backup);
}

inline void removeTree(const fs::path& path) {
    std::error_code error;
    fs::remove_all(path, error);
}

inline std::uint64_t hashBytes(const uint8_t* data, size_t count) noexcept {
    std::uint64_t hash = 14695981039346656037ull;
    for (size_t i = 0; i < count; ++i) {
        hash ^= data[i];
        hash *= 1099511628211ull;
    }
    return hash;
}

[[noreturn]] inline void fail(const char* message) {
    throw std::runtime_error(std::string("Fuzz property failed: ") + message);
}
}
