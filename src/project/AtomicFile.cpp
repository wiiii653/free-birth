#include "AtomicFile.h"
#include <array>
#include <fstream>
#include <random>
#include <stdexcept>
#ifdef _WIN32
#include <io.h>
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

namespace fb {
namespace fs = std::filesystem;
AtomicFile::AtomicFile(const fs::path& path) : destination(path), temporary(path) {
    temporary += "." + std::to_string(std::random_device{}()) + ".tmp";
#ifdef _WIN32
    stream = _wfopen(temporary.c_str(), L"wbx");
#else
    // Keep private sessions private, including staging files and backups.
    const int fd = open(temporary.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (fd >= 0) {
        stream = fdopen(fd, "wb");
        if (!stream) {
            close(fd);
            unlink(temporary.c_str());
        }
    }
#endif
    if (!stream) throw std::runtime_error("Cannot create a temporary file. Check directory permissions.");
}

AtomicFile::~AtomicFile() {
    if (stream) std::fclose(stream);
    std::error_code ec;
    if (!temporary.empty()) fs::remove(temporary, ec);
}

void AtomicFile::write(const void* data, size_t count) {
    if (std::fwrite(data, 1, count, stream) != count)
        throw std::runtime_error("Write failed. Check free disk space.");
}

void AtomicFile::patch(std::uint64_t offset, const void* data, size_t count) {
#ifdef _WIN32
    const int sought = _fseeki64(stream, static_cast<__int64>(offset), SEEK_SET);
#else
    const int sought = fseeko(stream, static_cast<off_t>(offset), SEEK_SET);
#endif
    if (sought != 0)
        throw std::runtime_error("Cannot seek in the temporary file.");
    if (std::fwrite(data, 1, count, stream) != count)
        throw std::runtime_error("Write failed. Check free disk space.");
}

void AtomicFile::commit(bool backup) {
    if (std::fflush(stream)) throw std::runtime_error("Unable to flush file.");
#ifdef _WIN32
    const int result = _commit(_fileno(stream));
#else
    const int result = fsync(fileno(stream));
#endif
    const int closed = std::fclose(stream);
    stream = nullptr;
    if (result || closed) throw std::runtime_error("Unable to sync file.");
    if (backup && fs::exists(destination)) {
        if (!fs::is_regular_file(fs::symlink_status(destination)))
            throw std::runtime_error("Save to a regular project file.");
        auto path = destination;
        path += ".bak";
        AtomicFile previous(path);
        std::ifstream input(destination, std::ios::binary);
        std::array<char, 16384> bytes;
        while (input.read(bytes.data(), bytes.size()) || input.gcount())
            previous.write(bytes.data(), size_t(input.gcount()));
        if (!input.eof() || input.bad()) throw std::runtime_error("Cannot back up the previous file.");
        previous.commit(false);
    }
#ifdef _WIN32
    if (!MoveFileExW(temporary.c_str(), destination.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        throw std::runtime_error("Cannot replace the destination file.");
#else
    fs::rename(temporary, destination);
#endif
    temporary.clear();
#ifndef _WIN32
    const auto parent = destination.has_parent_path() ? destination.parent_path() : fs::path(".");
    const int fd = open(parent.c_str(), O_RDONLY | O_DIRECTORY);
    if (fd >= 0) {
        fsync(fd);
        close(fd);
    }
#endif
}
}
