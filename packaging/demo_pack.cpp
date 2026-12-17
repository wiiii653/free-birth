// Re-save the demo songs and kits from an earlier pack and render them offline.
// demo_pack.py runs this tool and assembles the archive.
#include "export/Wave.h"
#include "midi/SequenceFile.h"
#include <iostream>
#include <stdexcept>
#include <string>

using namespace fb;
namespace fs = std::filesystem;

static void require(bool ok, const std::string& message) {
    if (!ok) throw std::runtime_error(message);
}

// Accept packs saved before and after the .fbproj extension and Drum 08/09 names.
static fs::path find(const fs::path& folder, const char* current, const char* legacy) {
    const auto file = folder / current;
    return fs::exists(file) ? file : folder / legacy;
}

static void song(const fs::path& from, const fs::path& to, const std::string& name) {
    const auto project = Project::load(find(from, (name + ".fbproj").c_str(), (name + ".rbnext").c_str()));
    require(!project.missing(), name + ": missing samples");
    require(project.song.enabled, name + ": Song is off");
    const auto file = to / (name + ".fbproj");
    project.save(file);
    const auto saved = Project::load(file);
    require(saved == project, name + ": settings changed after saving");
    require(Wave{}.render(saved, to / (name + ".wav")), name + ": WAV export stopped");
    midi::exportSequence(to / (name + ".mid"), saved, Wave{}.bars);
}

static void kit(const fs::path& from, const fs::path& to, const char* name, const char* legacy, int rows) {
    const auto preset = DrumPreset::load(find(from, name, legacy), rows);
    preset.save(to / name);
    require(DrumPreset::load(to / name, rows) == preset, std::string(name) + ": sounds changed after saving");
}

int main(int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "Usage: demo_pack <extracted earlier pack> <empty output folder>\n";
        return 2;
    }
    try {
        const fs::path from = argv[1], to = argv[2];
        song(from, to, "01 Glass Harbor");
        song(from, to, "02 Velvet Circuit");
        kit(from, to, "Ember 08.fbkit", "Ember 808.fbkit", drums::Machine::laneCount(drums::Kit::round));
        kit(from, to, "Prism 09.fbkit", "Prism 909.fbkit", drums::Machine::laneCount(drums::Kit::punch));
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
