#include "project/Settings.h"
#include <doctest/doctest.h>
#include <fstream>
#include <random>

namespace {
namespace fs = std::filesystem;
struct Folder {
    fs::path path = fs::temp_directory_path() / ("natterjack-settings-" + std::to_string(std::random_device{}()));
    Folder() { fs::create_directories(path); }
    ~Folder() { std::error_code ignored; fs::remove_all(path, ignored); }
};
void write(const fs::path& file, const std::string& text) {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << text;
}
std::string read(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
}

TEST_CASE("Settings from the earlier name are copied once and left in place") {
    Folder data;
    const auto old = data.path / "FreeBirth", now = data.path / "Natterjack";
    CHECK_FALSE(fb::adoptOldSettings(data.path));
    CHECK_FALSE(fs::exists(now));

    write(old / "MidiRoutes.json", "routes");
    write(old / "Favorites.txt", "stars");
    write(old / "FreeBirth Samples" / "1.wav", "audio");
    CHECK(fb::adoptOldSettings(data.path));
    CHECK(read(now / "MidiRoutes.json") == "routes");
    CHECK(read(now / "Favorites.txt") == "stars");
    CHECK(read(now / "FreeBirth Samples" / "1.wav") == "audio");
    CHECK(read(old / "MidiRoutes.json") == "routes");
    CHECK(std::distance(fs::directory_iterator(data.path), fs::directory_iterator{}) == 2);

    // Later starts keep what was saved since.
    write(now / "MidiRoutes.json", "newer");
    CHECK_FALSE(fb::adoptOldSettings(data.path));
    CHECK(read(now / "MidiRoutes.json") == "newer");
}

TEST_CASE("Settings already saved under the new name are never replaced") {
    Folder data;
    write(data.path / "FreeBirth" / "Favorites.txt", "old");
    fs::create_directories(data.path / "Natterjack");
    CHECK_FALSE(fb::adoptOldSettings(data.path));
    CHECK(fs::is_empty(data.path / "Natterjack"));
    CHECK(read(data.path / "FreeBirth" / "Favorites.txt") == "old");
}
