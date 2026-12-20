#include "Project.h"
#include "AtomicFile.h"
#include "Migrate.h"
#include <algorithm>
#include <cctype>
#include <charconv>
#include <fstream>
#include <set>
#include <nlohmann/json.hpp>

namespace fb {
namespace {
using Json = nlohmann::json;
constexpr const char* recoveryNames[]{"Recovery.fbproj", "Recovery.fbproj.bak",
                                      "Recovery.rbnext", "Recovery.rbnext.bak"};

bool hasExtension(const std::filesystem::path& file, const char* wanted) {
    auto extension = file.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char c) { return char(std::tolower(c)); });
    return extension == wanted;
}
constexpr int laneCounts[] = {1, 1, drums::Machine::laneCount(drums::Kit::round),
                              drums::Machine::laneCount(drums::Kit::punch)};
constexpr size_t projectLimit = 4 * 1024 * 1024;
constexpr size_t kitLimit = 1024 * 1024;

bool defaultBank(const Bank& bank, int rows) {
    if (bank.length != 16 || int(bank.lanes.size()) != rows) return false;
    for (const auto& lane : bank.lanes)
        for (const auto& step : lane)
            if (!(step == Step{})) return false;
    return true;
}

bool usesPatternPages(const Project& p) {
    for (int i = 0; i < 4; ++i) {
        const auto& t = p.tracks[i];
        if (t.selected >= Pattern::pageSize) return true;
        const int rows = t.voicing ? Poly::count : laneCounts[i];
        for (int b = Pattern::pageSize; b < Pattern::slots; ++b)
            if (!defaultBank(t.banks[b], rows)) return true;
    }
    for (const auto& scene : p.song.scenes)
        for (int clip : scene.clips)
            if (clip != Scene::rest && clip >= Pattern::pageSize) return true;
    return false;
}

bool usesSongExtension(const Project& p) {
    if (p.song.length > 16) return true;
    for (int i = 16; i < Song::capacity; ++i)
        if (!(p.song.scenes[i] == Scene{})) return true;
    return false;
}

bool usesNewLocks(const Project& p) {
    for (const auto& track : p.tracks)
        for (const auto& bank : track.banks)
            for (const auto& lane : bank.lanes)
                for (const auto& step : lane)
                    if (step.lockC >= 0 || step.lockD >= 0 || step.lockE >= 0) return true;
    return false;
}

bool usesSends(const Project& p) {
    for (const auto& track : p.tracks)
        if (track.delaySend > 0 || track.reverbSend > 0) return true;
    return false;
}

bool usesCrunch(const Project& p) {
    const fx::Crunch::Settings defaults;
    for (const auto& track : p.tracks)
        if (!(track.crunch == defaults)) return true;
    return false;
}

bool usesChip(const Project& p) {
    const chip::Settings defaults;
    for (const auto& settings : p.chips)
        if (!(settings == defaults)) return true;
    return false;
}

bool hasReferences(const Project& p) {
    for (const auto& kit : p.samples)
        for (const auto& s : kit)
            if (s.assigned()) return true;
    return false;
}

void check(bool valid, const char* message) {
    if (!valid) throw std::runtime_error(message);
}

void arraySize(const Json& value, size_t count) {
    check(value.is_array() && value.size() == count, "Wrong number of tracks, patterns, rows or steps.");
}

int number(const Json& value, int lo, int hi) {
    if (value.is_number_unsigned())
        check(value.get<uint64_t>() <= uint64_t(hi), "Out of range project integer.");
    check(value.is_number_integer() && value >= lo && value <= hi, "Invalid project parameter.");
    return value.get<int>();
}

void setPatch(acid::Controls& controls, const acid::Patch& patch) {
    for (int j = 0; j < acid::count; ++j)
        controls.set(acid::Param(j), int(patch[j]));
}

void references(Json& refs, int index, const drums::Samples& samples) {
    for (int row = 0; row < drums::rows; ++row) {
        const auto& s = samples[row];
        if (!s.assigned()) continue;
        refs.push_back({{"kit", index}, {"row", row}, {"id", s.id}, {"name", s.name},
                        {"start", s.start}, {"end", s.end}, {"attack", s.attack}, {"fade", s.fade},
                        {"gain", s.gain}, {"normalize", s.normalize}});
    }
}

void readReferences(const Json& refs, drums::Samples* sets, int count, int rows = 0) {
    check(refs.is_array() && refs.size() <= size_t(count * drums::rows), "Invalid sample list.");
    for (const auto& entry : refs) {
        const int kit = number(entry.at("kit"), 0, count - 1);
        auto& s = sets[kit][number(entry.at("row"), 0, (rows ? rows : laneCounts[kit + 2]) - 1)];
        const auto& id = entry.at("id");
        check(!s.assigned() && (id.is_number_unsigned() || (id.is_number_integer() && id > 0)),
              "Invalid or duplicate sample.");
        s.id = id.get<std::uint64_t>();
        s.name = entry.at("name").get<std::string>();
        check(s.id && !s.name.empty() && s.name.size() <= 255 && s.name.find_first_of("\r\n\0", 0, 3) == s.name.npos,
              "Invalid sample name or key.");
        s.start = number(entry.at("start"), 0, 9999);
        s.end = number(entry.at("end"), s.start + 1, 10000);
        s.attack = number(entry.at("attack"), 1, 500);
        s.fade = number(entry.at("fade"), 1, 1000);
        s.gain = number(entry.at("gain"), -36, 12);
        s.normalize = entry.at("normalize").get<bool>();
    }
}

// Neither the display name nor a path from the document is used for file access.
void resolve(const std::filesystem::path& file, drums::Samples& samples) {
    namespace fs = std::filesystem;
    for (auto& s : samples) {
        if (!s.assigned()) continue;
        for (const auto* folder : {samplesFolder, oldSamplesFolder}) {
            if (s.audio) break;
            const auto dir = file.parent_path() / folder;
            const auto path = dir / drums::Sample::filename(s.id);
            try {
                if (!fs::is_directory(fs::symlink_status(dir)) || !fs::is_regular_file(fs::symlink_status(path))) continue;
                const auto wav = drums::Sample::load(path);
                if (wav.id == s.id) s.audio = wav.audio;
            } catch (const std::runtime_error&) {} // Missing or damaged. Keep assignment for relink.
        }
    }
}

void validateProject(const Project& p) {
    check(p.tempo >= Clock::minBpm && p.tempo <= Clock::maxBpm, "Invalid tempo.");
    check(p.master >= Engine::minGain && p.master <= Engine::maxGain, "Invalid master gain.");
    check(p.swing >= 50 && p.swing <= 75, "Invalid swing.");
    check(p.seed >= 1 && p.seed <= 99999, "Invalid seed.");
    check(p.effects.division >= 1 && p.effects.division <= 4, "Invalid effect division.");
    for (int i = 0; i < fx::count; ++i) {
        const auto& range = fx::ranges[i];
        check(p.effects.values[i] >= range.low && p.effects.values[i] <= range.high, "Invalid effect value.");
        for (int s = 0; s < Clock::steps; ++s) {
            const int value = p.effects.lanes[i][s];
            check(value == fx::manual || (value >= range.low && value <= range.high), "Invalid automation point.");
        }
    }
    for (int i = 0; i < fx::bus::count; ++i) {
        const auto& spec = fx::bus::specs[i];
        check(p.effects.sound[i] >= spec.low && p.effects.sound[i] <= spec.high, "Invalid sound control.");
    }
    for (int i = 0; i < 2; ++i) {
        for (int k = 0; k < acid::count; ++k) {
            const auto& range = acid::ranges[k];
            check(p.synths[i][k] >= range.low && p.synths[i][k] <= range.high, "Invalid synth control.");
        }
        for (int k = 0; k < chip::count; ++k) {
            const auto& range = chip::ranges[k];
            check(p.chips[i].values[k] >= range.low && p.chips[i].values[k] <= range.high,
                  "Invalid chip control.");
        }
        check(p.kits[i].size() == size_t(laneCounts[i + 2]), "Incomplete kit.");
        for (const auto& tone : p.kits[i]) {
            check(tone.pitch >= -12 && tone.pitch <= 12 && tone.decay >= 20 && tone.decay <= 200
                  && tone.level >= 0 && tone.level <= 100 && tone.trim >= 0 && tone.trim <= 90,
                  "Invalid drum tone.");
        }
        for (int row = 0; row < drums::rows; ++row) {
            const auto& s = p.samples[i][row];
            if (!s.assigned()) continue;
            check(row < laneCounts[i + 2], "Invalid sample row.");
            check(!s.name.empty() && s.name.size() <= 255
                  && s.name.find_first_of("\r\n\0", 0, 3) == s.name.npos, "Invalid sample name or key.");
            check(s.start >= 0 && s.start <= 9999 && s.end > s.start && s.end <= 10000
                  && s.attack >= 1 && s.attack <= 500 && s.fade >= 1 && s.fade <= 1000
                  && s.gain >= -36 && s.gain <= 12, "Invalid sample assignment.");
        }
    }
    std::set<int> used;
    for (int i = 0; i < midi::Mapping::targets; ++i) {
        const int key = p.mapping.keys[i];
        check(key >= -1 && key <= 2047, "Invalid MIDI assignment.");
        check(key == -1 || used.insert(key).second, "Duplicate MIDI assignment.");
    }
    check(p.song.length >= 1 && p.song.length <= Song::capacity, "Invalid song length.");
    for (const auto& scene : p.song.scenes) {
        check(scene.bars >= 1 && scene.bars <= 8, "Invalid scene length.");
        check(scene.duration >= 0 && scene.duration <= 128, "Invalid scene duration.");
        for (int clip : scene.clips)
            check(clip == Scene::rest || (clip >= 0 && clip < Pattern::slots), "Invalid pattern clip.");
    }
    for (int i = 0; i < 4; ++i) {
        const auto& t = p.tracks[i];
        check(t.gain >= -60 && t.gain <= 6 && t.pan >= -100 && t.pan <= 100
              && t.delaySend >= 0 && t.delaySend <= 100
              && t.reverbSend >= 0 && t.reverbSend <= 100, "Invalid mixer setting.");
        for (int k = 0; k < fx::Crunch::count; ++k) {
            const auto& range = fx::Crunch::ranges[size_t(k)];
            check(t.crunch.values[size_t(k)] >= range.low && t.crunch.values[size_t(k)] <= range.high,
                  "Invalid Crunch setting.");
        }
        check(t.resolution >= 0 && t.resolution <= 3, "Invalid resolution.");
        check(t.voicing >= 0 && t.voicing <= (i < 2 ? Poly::solo : Poly::mono), "Invalid voice mode.");
        check(t.selected >= 0 && t.selected < Pattern::slots, "Invalid selected bank.");
        const int rows = t.voicing ? Poly::count : laneCounts[i];
        for (const auto& bank : t.banks) {
            check(bank.length >= 1 && bank.length <= Pattern::capacity, "Invalid pattern length.");
            check(int(bank.lanes.size()) == rows, "Incomplete bank.");
            for (const auto& lane : bank.lanes)
                for (const auto& s : lane) {
                    check(s.note >= Pattern::minNote && s.note <= Pattern::maxNote, "Invalid step note.");
                    check(s.velocity >= 1 && s.velocity <= 127 && s.gate >= 1 && s.gate <= 100,
                          "Invalid step level.");
                    check(s.probability >= 0 && s.probability <= 100, "Invalid step probability.");
                    check(s.ratchets >= 1 && s.ratchets <= 4, "Invalid step ratchets.");
                    check(s.lockA >= -1 && s.lockA <= 100 && s.lockB >= -1 && s.lockB <= 100
                          && s.lockC >= -1 && s.lockC <= 100 && s.lockD >= -1 && s.lockD <= 100
                          && s.lockE >= -1 && s.lockE <= 100, "Invalid step lock.");
                    check(i < 2 || (s.lockD == -1 && s.lockE == -1), "Invalid drum step lock.");
                    check(s.shift >= -12 && s.shift <= 12, "Invalid step shift.");
                }
        }
    }
}

void appendNumber(std::string& out, auto value) {
    char buffer[32];
    const auto result = std::to_chars(buffer, buffer + sizeof(buffer), value);
    out.append(buffer, result.ptr);
}

void appendBool(std::string& out, bool value) { out += value ? "true" : "false"; }

void appendKey(std::string& out, const char* name) {
    out.push_back('"');
    out += name;
    out += "\":";
}

void appendIntList(std::string& out, const auto& values) {
    out.push_back('[');
    bool first = true;
    for (auto value : values) {
        if (!first) out.push_back(',');
        first = false;
        appendNumber(out, int(value));
    }
    out.push_back(']');
}

void appendSteps(std::string& out, const Pattern::Steps& steps, bool synth, bool schema8) {
    out.push_back('[');
    for (int i = 0; i < Pattern::capacity; ++i) {
        if (i) out.push_back(',');
        const auto& s = steps[i];
        out.push_back('[');
        appendNumber(out, s.note); out.push_back(',');
        appendNumber(out, s.velocity); out.push_back(',');
        appendNumber(out, s.gate); out.push_back(',');
        appendBool(out, s.enabled); out.push_back(',');
        appendBool(out, s.accent); out.push_back(',');
        appendBool(out, s.slide); out.push_back(',');
        appendNumber(out, s.probability); out.push_back(',');
        appendNumber(out, s.ratchets); out.push_back(',');
        appendNumber(out, s.lockA); out.push_back(',');
        appendNumber(out, s.lockB); out.push_back(',');
        appendNumber(out, s.shift); out.push_back(',');
        appendBool(out, s.protect);
        if (schema8 && (s.lockC >= 0 || s.lockD >= 0 || s.lockE >= 0)) {
            out.push_back(',');
            appendNumber(out, s.lockC);
            if (synth) {
                out.push_back(','); appendNumber(out, s.lockD);
                out.push_back(','); appendNumber(out, s.lockE);
            }
        }
        out.push_back(']');
    }
    out.push_back(']');
}

std::string encode(const Project& p) {
    const bool crunchData = usesCrunch(p);
    const bool chipData = usesChip(p);
    const bool schema9 = crunchData || chipData;
    const bool sendData = usesSends(p);
    const bool pages = usesPatternPages(p) || usesSongExtension(p) || usesNewLocks(p)
                       || sendData || schema9;
    const bool expanded = p.tracks[0].voicing || p.tracks[1].voicing;
    const int schema = schema9 ? 9 : pages ? 8 : expanded ? 7 : hasReferences(p) ? 6 : 5;
    std::string out;
    out.reserve(128 * 1024);
    out.push_back('{');
    appendKey(out, "appVersion"); out += Json(std::string(NATTERJACK_VERSION)).dump(); out.push_back(',');
    appendKey(out, "assetReferences"); out.push_back('[');
    bool first = true;
    for (int kit = 0; kit < 2; ++kit)
        for (int row = 0; row < drums::rows; ++row) {
            const auto& s = p.samples[kit][row];
            if (!s.assigned()) continue;
            if (!first) out.push_back(',');
            first = false;
            out.push_back('{');
            appendKey(out, "attack"); appendNumber(out, s.attack); out.push_back(',');
            appendKey(out, "end"); appendNumber(out, s.end); out.push_back(',');
            appendKey(out, "fade"); appendNumber(out, s.fade); out.push_back(',');
            appendKey(out, "gain"); appendNumber(out, s.gain); out.push_back(',');
            appendKey(out, "id"); appendNumber(out, s.id); out.push_back(',');
            appendKey(out, "kit"); appendNumber(out, kit); out.push_back(',');
            appendKey(out, "name"); out += Json(s.name).dump(); out.push_back(',');
            appendKey(out, "normalize"); appendBool(out, s.normalize); out.push_back(',');
            appendKey(out, "row"); appendNumber(out, row); out.push_back(',');
            appendKey(out, "start"); appendNumber(out, s.start);
            out.push_back('}');
        }
    out += "],";
    appendKey(out, "automation"); out.push_back('[');
    for (int i = 0; i < fx::count; ++i) {
        if (i) out.push_back(',');
        appendIntList(out, p.effects.lanes[i]);
    }
    out += "],";
    appendKey(out, "effects"); out += "{\"bypass\":"; appendBool(out, p.effects.bypass);
    out += ",\"division\":"; appendNumber(out, p.effects.division);
    out += ",\"values\":"; appendIntList(out, p.effects.values); out.push_back('}'); out.push_back(',');
    appendKey(out, "instruments"); out += "{\"acid\":[";
    for (int i = 0; i < 2; ++i) {
        if (i) out.push_back(',');
        out.push_back('[');
        for (int k = 0; k < acid::sub; ++k) {
            if (k) out.push_back(',');
            appendNumber(out, int(p.synths[i][k]));
        }
        out.push_back(']');
    }
    out += "],\"kits\":[";
    for (int i = 0; i < 2; ++i) {
        if (i) out.push_back(',');
        out.push_back('[');
        for (int k = 0; k < int(p.kits[i].size()); ++k) {
            if (k) out.push_back(',');
            const auto& tone = p.kits[i][k];
            out.push_back('[');
            appendNumber(out, tone.pitch); out.push_back(',');
            appendNumber(out, tone.decay); out.push_back(',');
            appendNumber(out, tone.level); out.push_back(',');
            appendNumber(out, tone.trim); out.push_back(',');
            appendBool(out, tone.reverse);
            out.push_back(']');
        }
        out.push_back(']');
    }
    out += "]";
    if (schema9 && chipData) {
        out += ",\"chip\":[";
        for (int i = 0; i < 2; ++i) {
            if (i) out.push_back(',');
            appendIntList(out, p.chips[i].values);
        }
        out.push_back(']');
    }
    out += "},\"midiCC\":"; appendIntList(out, p.mapping.keys); out.push_back(',');
    appendKey(out, "mixer");
    out += "{\"masterDb\":"; appendNumber(out, p.master);
    out += ",\"mute\":"; appendBool(out, p.mute);
    out += ",\"tracks\":[";
    for (int i = 0; i < 4; ++i) {
        if (i) out.push_back(',');
        const auto& t = p.tracks[i];
        out += "{\"gainDb\":"; appendNumber(out, t.gain);
        out += ",\"mute\":"; appendBool(out, t.mute);
        out += ",\"pan\":"; appendNumber(out, t.pan);
        out += ",\"solo\":"; appendBool(out, t.solo);
        if (sendData) {
            out += ",\"delaySend\":"; appendNumber(out, t.delaySend);
            out += ",\"reverbSend\":"; appendNumber(out, t.reverbSend);
        }
        if (schema == 9 && !(t.crunch == fx::Crunch::Settings{})) {
            out += ",\"crunch\":";
            appendIntList(out, t.crunch.values);
        }
        out.push_back('}');
    }
    out += "]},\"patterns\":[";
    const int bankCount = pages ? Pattern::slots : Pattern::pageSize;
    for (int i = 0; i < 4; ++i) {
        if (i) out.push_back(',');
        const auto& t = p.tracks[i];
        const int rows = t.voicing ? Poly::count : laneCounts[i];
        out += "{\"banks\":[";
        for (int b = 0; b < bankCount; ++b) {
            if (b) out.push_back(',');
            const auto& bank = t.banks[b];
            if (pages && defaultBank(bank, rows)) {
                out += "null";
                continue;
            }
            out += "{\"lanes\":[";
            for (int r = 0; r < int(bank.lanes.size()); ++r) {
                if (r) out.push_back(',');
                appendSteps(out, bank.lanes[r], i < 2, pages);
            }
            out += "],\"length\":"; appendNumber(out, bank.length); out.push_back('}');
        }
        out += "],\"resolution\":"; appendNumber(out, t.resolution);
        out += ",\"selected\":"; appendNumber(out, t.selected);
        if (schema >= 7) {
            out += ",\"voicing\":"; appendNumber(out, t.voicing);
        }
        out.push_back('}');
    }
    out += "],\"routing\":\"stereo\",\"schemaVersion\":";
    appendNumber(out, schema);
    out += ",\"song\":{\"enabled\":";
    appendBool(out, p.song.enabled);
    out += ",\"length\":"; appendNumber(out, p.song.length);
    int sceneCount = 16;
    if (pages)
        for (int i = 0; i < Song::capacity; ++i)
            if (i < p.song.length || !(p.song.scenes[i] == Scene{}))
                sceneCount = std::max(sceneCount, i + 1);
    out += ",\"scenes\":[";
    for (int i = 0; i < sceneCount; ++i) {
        if (i) out.push_back(',');
        const auto& scene = p.song.scenes[i];
        out += "{\"bars\":"; appendNumber(out, scene.bars);
        out += ",\"carry\":"; appendBool(out, scene.carry);
        out += ",\"clips\":[";
        for (int k = 0; k < 4; ++k) {
            if (k) out.push_back(',');
            const int clip = scene.clips[k];
            appendNumber(out, clip == Scene::rest ? (pages ? -1 : 4) : clip);
        }
        out += "],\"steps\":"; appendNumber(out, scene.duration);
        out.push_back('}');
    }
    out += "]},\"sound\":{\"bus\":"; appendIntList(out, p.effects.sound);
    out += ",\"voices\":[";
    for (int i = 0; i < 2; ++i) {
        if (i) out.push_back(',');
        out.push_back('[');
        for (int k = acid::sub; k < acid::count; ++k) {
            if (k > acid::sub) out.push_back(',');
            appendNumber(out, int(p.synths[i][k]));
        }
        out.push_back(']');
    }
    out += "]},\"transport\":{\"bpm\":"; appendNumber(out, p.tempo);
    out += ",\"seed\":"; appendNumber(out, p.seed);
    out += ",\"swing\":"; appendNumber(out, p.swing);
    out += "}}";
    return out;
}

Project decode(Json document) {
    const Json migrated = migrateProject(std::move(document));
    const Json& j = migrated;
    Project p;
    readReferences(j.at("assetReferences"), p.samples.data(), 2);
    for (auto& patch : p.synths)
        for (int i = acid::sub; i < acid::count; ++i) patch[i] = acid::ranges[i].initial;
    const auto& bus = j.at("sound").at("bus");
    arraySize(bus, fx::bus::count);
    for (int i = 0; i < fx::bus::count; ++i) {
        const auto& spec = fx::bus::specs[i];
        p.effects.sound[i] = number(bus[i], spec.low, spec.high);
    }
    const auto& voices = j.at("sound").at("voices");
    arraySize(voices, 2);
    for (int i = 0; i < 2; ++i) {
        arraySize(voices[i], acid::count - acid::sub);
        for (int k = acid::sub; k < acid::count; ++k) {
            const auto& spec = acid::ranges[k];
            p.synths[i][k] = number(voices[i][k - acid::sub], spec.low, spec.high);
        }
    }
    const auto& song = j.at("song");
    p.song.enabled = song.at("enabled").get<bool>();
    p.song.length = number(song.at("length"), 1, Song::capacity);
    const auto& storedScenes = song.at("scenes");
    check(storedScenes.is_array() && storedScenes.size() >= 16
          && storedScenes.size() <= size_t(Song::capacity),
          "Wrong number of tracks, patterns, rows or steps.");
    check(p.song.length <= int(storedScenes.size()), "Invalid song length.");
    const int storedCount = int(storedScenes.size());
    for (int i = 0; i < storedCount; ++i) {
        const auto& data = storedScenes[i];
        auto& scene = p.song.scenes[i];
        scene.bars = number(data.at("bars"), 1, 8);
        scene.duration = number(data.at("steps"), 0, 128);
        scene.carry = data.at("carry").get<bool>();
        arraySize(data.at("clips"), 4);
        for (int k = 0; k < 4; ++k)
            scene.clips[k] = number(data.at("clips")[k], -1, Pattern::slots - 1);
    }
    const auto& cc = j.at("midiCC");
    arraySize(cc, midi::Mapping::targets);
    std::set<int> used;
    for (int i = 0; i < midi::Mapping::targets; ++i) {
        const auto key = number(cc[i], -1, 2047);
        check(key == -1 || used.insert(key).second, "Duplicate MIDI assignment.");
        p.mapping.keys[i] = key;
    }
    p.swing = number(j.at("transport").at("swing"), 50, 75);
    p.seed = number(j.at("transport").at("seed"), 1, 99999);
    const auto& settings = j.at("effects");
    const auto& lanes = j.at("automation");
    p.effects.division = number(settings.at("division"), 1, 4);
    p.effects.bypass = settings.at("bypass").get<bool>();
    arraySize(settings.at("values"), fx::count);
    arraySize(lanes, fx::count);
    for (int i = 0; i < fx::count; ++i) {
        const auto& range = fx::ranges[i];
        p.effects.values[i] = number(settings.at("values")[i], range.low, range.high);
        arraySize(lanes[i], Clock::steps);
        for (int s = 0; s < Clock::steps; ++s) {
            const int value = number(lanes[i][s], fx::manual, range.high);
            check(value == fx::manual || value >= range.low, "Invalid automation point.");
            p.effects.lanes[i][s] = value;
        }
    }
    const auto& mixer = j.at("mixer");
    p.tempo = number(j.at("transport").at("bpm"), Clock::minBpm, Clock::maxBpm);
    p.master = number(mixer.at("masterDb"), Engine::minGain, Engine::maxGain);
    p.mute = mixer.at("mute").get<bool>();
    const auto& instruments = j.at("instruments");
    const auto& synths = instruments.at("acid");
    const auto& kits = instruments.at("kits");
    arraySize(synths, 2);
    arraySize(kits, 2);
    for (int i = 0; i < 2; ++i) {
        arraySize(synths[i], acid::sub);
        for (int a = 0; a < acid::sub; ++a) {
            auto r = acid::ranges[a];
            p.synths[i][a] = number(synths[i][a], r.low, r.high);
        }
        arraySize(kits[i], laneCounts[i + 2]);
        for (const auto& t : kits[i]) {
            arraySize(t, 5);
            p.kits[i].push_back({number(t[0], -12, 12), number(t[1], 20, 200),
                                 number(t[2], 0, 100), number(t[3], 0, 90), t[4].get<bool>()});
        }
    }
    if (instruments.contains("chip")) {
        const auto& chipData = instruments.at("chip");
        arraySize(chipData, 2);
        for (int synth = 0; synth < 2; ++synth) {
            arraySize(chipData[synth], chip::count);
            for (int k = 0; k < chip::count; ++k) {
                const auto& range = chip::ranges[k];
                p.chips[synth].values[k] = number(chipData[synth][k], range.low, range.high);
            }
        }
    }
    arraySize(mixer.at("tracks"), 4);
    arraySize(j.at("patterns"), 4);
    for (int i = 0; i < 4; ++i) {
        auto& t = p.tracks[i];
        const auto& m = mixer.at("tracks")[i];
        t.gain = number(m.at("gainDb"), -60, 6);
        t.pan = number(m.at("pan"), -100, 100);
        t.mute = m.at("mute").get<bool>();
        t.solo = m.at("solo").get<bool>();
        if (m.contains("delaySend")) t.delaySend = number(m.at("delaySend"), 0, 100);
        if (m.contains("reverbSend")) t.reverbSend = number(m.at("reverbSend"), 0, 100);
        if (m.contains("crunch")) {
            const auto& c = m.at("crunch");
            arraySize(c, fx::Crunch::count);
            for (int k = 0; k < fx::Crunch::count; ++k) {
                const auto& range = fx::Crunch::ranges[size_t(k)];
                t.crunch.values[size_t(k)] = number(c[size_t(k)], range.low, range.high);
            }
        }
        const auto& pat = j.at("patterns")[i];
        t.voicing = number(pat.at("voicing"), 0, i < 2 ? Poly::solo : Poly::mono);
        t.resolution = number(pat.at("resolution"), 0, 3);
        t.selected = number(pat.at("selected"), 0, Pattern::slots - 1);
        const auto& banks = pat.at("banks");
        arraySize(banks, Pattern::slots);
        const int rows = t.voicing ? Poly::count : laneCounts[i];
        for (int b = 0; b < Pattern::slots; ++b) {
            auto& bank = t.banks[b];
            if (banks[b].is_null()) {
                bank.length = 16;
                bank.lanes.assign(rows, Pattern::Steps{});
                continue;
            }
            check(banks[b].is_object(), "Invalid pattern entry.");
            bank.length = number(banks[b].at("length"), 1, Pattern::capacity);
            const auto& laneRows = banks[b].at("lanes");
            arraySize(laneRows, rows);
            for (const auto& lane : laneRows) {
                arraySize(lane, Pattern::capacity);
                auto& row = bank.lanes.emplace_back();
                int col = 0;
                for (const auto& s : lane) {
                    const size_t full = i < 2 ? 15 : 13;
                    check(s.is_array() && (s.size() == 12 || s.size() == full),
                          "Wrong number of tracks, patterns, rows or steps.");
                    const bool longStep = s.size() == full;
                    auto& step = row[col++];
                    step = {number(s[0], Pattern::minNote, Pattern::maxNote),
                            number(s[1], 1, 127), number(s[2], 1, 100),
                            s[3].get<bool>(), s[4].get<bool>(), s[5].get<bool>()};
                    step.shift = number(s[10], -12, 12);
                    step.protect = s[11].get<bool>();
                    step.probability = number(s[6], 0, 100);
                    step.ratchets = number(s[7], 1, 4);
                    step.lockA = number(s[8], -1, 100);
                    step.lockB = number(s[9], -1, 100);
                    if (longStep) {
                        step.lockC = number(s[12], -1, 100);
                        if (i < 2) {
                            step.lockD = number(s[13], -1, 100);
                            step.lockE = number(s[14], -1, 100);
                        }
                    }
                }
            }
        }
    }
    return p;
}
}

Project Project::capture(const Engine& e) {
    Project p;
    p.song = e.timeline.read();
    p.mapping = e.mapping;
    p.tempo = e.bpm();
    p.swing = e.swing.load();
    p.seed = e.seed.load();
    p.effects = e.effects.read();
    p.master = e.gainDb();
    p.mute = e.isMuted();
    for (int i = 0; i < 2; ++i) {
        p.samples[i] = e.kits[i].custom();
        p.synths[i] = e.bass[i].synth.read();
        p.chips[i] = e.bass[i].chip.read();
        check(e.kits[i].size() == laneCounts[i + 2], "Kit layout differs from the project schema.");
        for (int k = 0; k < e.kits[i].size(); ++k)
            p.kits[i].push_back(e.kits[i].lanes[k].tone());
    }
    for (int i = 0; i < 4; ++i) {
        const auto& t = e.tracks[i];
        auto& c = p.tracks[i];
        c.voicing = i < 2 ? e.bass[i].mode.load() : Poly::mono;
        c.selected = t.selected();
        c.resolution = t.resolution.load();
        c.gain = t.gain.load();
        c.pan = t.pan.load();
        c.mute = t.muted.load();
        c.solo = t.solo.load();
        c.delaySend = t.delaySend.load();
        c.reverbSend = t.reverbSend.load();
        c.crunch = t.crunch.read();
        for (int b = 0; b < Pattern::slots; ++b) {
            auto& bank = c.banks[b];
            bank.length = t.lengths[b].load();
            const int count = c.voicing ? Poly::count : laneCounts[i];
            bank.lanes.resize(count);
            for (int k = 0; k < count; ++k) {
                const auto& pattern = i < 2 ? e.bass[i].lane(k) : e.kits[i - 2].lanes[k].pattern;
                for (int s = 0; s < Pattern::capacity; ++s)
                    bank.lanes[k][s] = pattern.get(s, b);
            }
        }
    }
    return p;
}

void Project::apply(Engine& e) const {
    for (int i = 0; i < 2; ++i)
        check(kits[i].size() == size_t(laneCounts[i + 2]), "Incomplete kit.");
    for (int i = 0; i < 2; ++i)
        for (int k = 0; k < chip::count; ++k) {
            const auto& range = chip::ranges[k];
            check(chips[i].values[k] >= range.low && chips[i].values[k] <= range.high,
                  "Invalid chip control.");
        }
    for (const auto& scene : song.scenes)
        for (int clip : scene.clips)
            check(clip == Scene::rest || (clip >= 0 && clip < Pattern::slots), "Invalid pattern clip.");
    for (int i = 0; i < 4; ++i) {
        check(tracks[i].selected >= 0 && tracks[i].selected < Pattern::slots, "Invalid selected bank.");
        const int mode = tracks[i].voicing;
        check(mode >= 0 && mode <= (i < 2 ? Poly::solo : Poly::mono), "Invalid voice mode.");
        for (int k = 0; k < fx::Crunch::count; ++k) {
            const auto& range = fx::Crunch::ranges[size_t(k)];
            check(tracks[i].crunch.values[size_t(k)] >= range.low
                  && tracks[i].crunch.values[size_t(k)] <= range.high, "Invalid Crunch setting.");
        }
        for (auto& bank : tracks[i].banks) {
            check(bank.length >= 1 && bank.length <= Pattern::capacity, "Invalid pattern length.");
            check(bank.lanes.size() == size_t(mode ? Poly::count : laneCounts[i]), "Incomplete bank.");
        }
    }
    e.stop();
    e.monitor(false);
    e.timeline.apply(song);
    e.mapping = mapping;
    e.setTempo(tempo);
    e.swing.store(swing);
    e.seed.store(seed);
    e.effects.apply(effects);
    e.setGain(master);
    e.mute(mute);
    for (int i = 0; i < 2; ++i) {
        e.bass[i].chip.apply(chips[i]);
        e.kits[i].assign(samples[i]);
        setPatch(e.bass[i].synth, synths[i]);
        for (int k = 0; k < e.kits[i].size(); ++k)
            e.kits[i].lanes[k].setTone(kits[i][k]);
    }
    for (int i = 0; i < 4; ++i) {
        const auto& c = tracks[i];
        auto& t = e.tracks[i];
        if (i < 2) e.bass[i].mode.store(c.voicing);
        e.selectSlot(i, c.selected);
        t.resolution.store(c.resolution);
        t.gain.store(c.gain);
        t.pan.store(c.pan);
        t.muted.store(c.mute);
        t.solo.store(c.solo);
        t.delaySend.store(c.delaySend);
        t.reverbSend.store(c.reverbSend);
        t.crunch.apply(c.crunch);
        for (int b = 0; b < Pattern::slots; ++b) {
            t.beginEdit(b);
            t.lengths[b].store(c.banks[b].length);
            const auto& lanes = c.banks[b].lanes;
            for (int k = 0; k < (i < 2 ? Poly::count : laneCounts[i]); ++k) {
                auto& pattern = i < 2 ? e.bass[i].lane(k) : e.kits[i - 2].lanes[k].pattern;
                for (int s = 0; s < Pattern::capacity; ++s)
                    pattern.write(s, k < int(lanes.size()) ? lanes[k][s] : Step{}, b);
            }
            t.endEdit(b);
        }
    }
}

static Json readDocument(const std::filesystem::path& file, size_t limit, const char* tooLarge) {
    std::ifstream input(file, std::ios::binary | std::ios::ate);
    const auto size = input.tellg();
    check(size > 0, "Cannot read project or file is empty.");
    check(size <= std::streamoff(limit), tooLarge);
    std::string data(size_t(size), '\0');
    input.seekg(0);
    check(bool(input.read(data.data(), std::streamsize(data.size()))), "Incomplete project.");
    check(data.find('\0') == std::string::npos, "Unexpected null byte in project.");
    try {
        std::vector<std::set<std::string>> keys;
        return Json::parse(data, [&](int depth, Json::parse_event_t event, Json& value) {
            check(depth <= 16, "Excessive project nesting.");
            if (event == Json::parse_event_t::object_start) keys.emplace_back();
            if (event == Json::parse_event_t::object_end) keys.pop_back();
            if (event == Json::parse_event_t::key)
                check(keys.back().insert(value.get<std::string>()).second, "Duplicate project field.");
            return true;
        });
    } catch (const Json::exception& error) {
        throw std::runtime_error(std::string("Invalid Natterjack project. ") + error.what());
    }
}

static void saveDocument(const Json& document, const std::filesystem::path& file,
                         size_t limit, const char* tooLarge) {
    const auto data = document.dump();
    check(data.size() <= limit, tooLarge);
    AtomicFile output(file);
    output.write(data.data(), data.size());
    output.commit(true);
}

Project Project::load(const std::filesystem::path& file) {
    try {
        auto state = decode(readDocument(file, projectLimit, "Project exceeds 4 MiB."));
        for (auto& kit : state.samples) resolve(file, kit);
        return state;
    } catch (const Json::exception& error) {
        throw std::runtime_error(std::string("Invalid Natterjack project. ") + error.what());
    }
}

bool Project::missing() const {
    for (const auto& kit : samples)
        for (const auto& s : kit) if (s.missing()) return true;
    return false;
}

void Project::save(const std::filesystem::path& file) const {
    validateProject(*this);
    const auto data = encode(*this);
    check(data.size() <= projectLimit, "Project exceeds 4 MiB.");
    for (const auto& kit : samples)
        for (const auto& s : kit) s.collect(file.parent_path() / samplesFolder);
    AtomicFile output(file);
    output.write(data.data(), data.size());
    output.commit(true);
}

std::filesystem::path projectSavePath(const std::filesystem::path& current) {
    if (!hasExtension(current, ".rbnext")) return current;
    auto target = current;
    target.replace_extension(".fbproj");
    std::error_code error;
    if (std::filesystem::exists(std::filesystem::symlink_status(target, error)))
        throw std::runtime_error("A .fbproj file already exists beside this legacy project. Use Save as to choose another name.");
    return target;
}

std::vector<std::filesystem::path> recoveryCandidates(const std::filesystem::path& directory) {
    std::vector<std::filesystem::path> result;
    for (const auto* name : recoveryNames) {
        auto file = directory / name;
        std::error_code error;
        if (std::filesystem::exists(std::filesystem::symlink_status(file, error))) result.push_back(std::move(file));
    }
    return result;
}

std::optional<Project> loadRecovery(const std::filesystem::path& directory) {
    for (const auto& file : recoveryCandidates(directory)) {
        try {
            return Project::load(file);
        } catch (const std::exception&) {}
    }
    return std::nullopt;
}

void clearRecovery(const std::filesystem::path& directory) {
    for (const auto* name : recoveryNames) {
        std::error_code error;
        std::filesystem::remove(directory / name, error);
    }
}

DrumPreset DrumPreset::capture(const drums::Machine& kit) {
    DrumPreset preset;
    preset.samples = kit.custom();
    for (int i = 0; i < kit.size(); ++i) preset.tones.push_back(kit.lanes[i].tone());
    return preset;
}

void DrumPreset::apply(drums::Machine& kit) const {
    check(tones.size() == size_t(kit.size()), "Select the matching kit first.");
    kit.assign(samples);
    for (int i = 0; i < kit.size(); ++i) kit.lanes[i].setTone(tones[i]);
}

static DrumPreset readPreset(const Json& doc, int rows) {
    check((rows == 11 || rows == 13) && number(doc.at("freeBirthKit"), 1, 1) == 1, "Invalid kit version.");
    const auto& tones = doc.at("tones");
    check(tones.is_array() && tones.size() == size_t(rows), "Kit layout differs. Select the matching Drum 08 or Drum 09 track.");
    DrumPreset preset;
    for (const auto& t : tones) {
        arraySize(t, 5);
        preset.tones.push_back({number(t[0], -12, 12), number(t[1], 20, 200),
            number(t[2], 0, 100), number(t[3], 0, 90), t[4].get<bool>()});
    }
    readReferences(doc.at("assetReferences"), &preset.samples, 1, rows);
    return preset;
}

DrumPreset DrumPreset::load(const std::filesystem::path& file, int rows) {
    auto result = readPreset(readDocument(file, kitLimit, "Kit exceeds 1 MiB."), rows);
    resolve(file, result.samples);
    return result;
}

void DrumPreset::save(const std::filesystem::path& file) const {
    Json doc = {{"freeBirthKit", 1}, {"assetReferences", Json::array()}};
    for (auto t : tones) doc["tones"].push_back(Json::array({t.pitch, t.decay, t.level, t.trim, t.reverse}));
    references(doc["assetReferences"], 0, samples);
    readPreset(doc, int(tones.size()));
    for (const auto& s : samples) {
        check(!s.missing(), "Relink missing samples before saving a kit.");
        s.collect(file.parent_path() / samplesFolder);
    }
    saveDocument(doc, file, kitLimit, "Kit exceeds 1 MiB.");
}

// Populate only the startup performance. File loads and New remain independent.
void loadLaunchBanks(Engine& e) {
    constexpr int pitches[2][3][16]{
        {{36,43,48,36,39,36,46,43,36,48,39,36,43,34,36,46},
         {36,36,36,39,43,43,39,36,34,34,36,43,46,43,39,36},
         {36,48,36,48,43,39,36,34,36,36,48,51,43,46,43,34}},
        {{60,55,58,60,55,51,55,58,60,63,60,55,58,55,51,55},
         {55,51,48,51,55,51,48,51,58,55,51,48,55,58,60,63},
         {48,55,60,63,60,58,55,51,48,55,58,60,63,58,55,51}}
    };
    constexpr unsigned rhythm[2][3]{{0xd5ad, 0x4949, 0xf7df}, {0x4a54, 0x2224, 0x5ada}};
    constexpr unsigned beats[2][3][drums::rows]{
        {{0x1511,0x1010,0,0xaaaa,0x0040,0x8000,0x0080,0,0x0400},
         {0x0101,0x1000,0,0x0202,0x0040,0x0080,0,0,0,0,0,0x2020},
         {0x5111,0x9010,0,0xaaaa,0,0x4000,0x2000,0x0800,0,0,0,0,0x1111}},
        {{0,0,0x1010,0x4141,0x0404,0,0,0,0x2080,0x0010},
         {0x0400,0,0x0010,0x0101,0x4004,0,0,0,0x0080},
         {0,0x8000,0x1010,0x1111,0x4444,0,0,0,0x0202,0x0100,0x0001}}
    };
    for (int i = 0; i < 2; ++i)
        for (int b = 0; b < 3; ++b) {
            e.tracks[i].beginEdit(b + 1);
            e.tracks[2 + i].beginEdit(b + 1);
            for (int n = 0; n < 16; ++n) {
                const auto bit = 1u << n;
                Step note{pitches[i][b][n], n % 4 ? 93 : 114, i ? 43 : 65,
                          bool(rhythm[i][b] & bit), n % 4 == 0, n == 3 || n == 10};
                e.bass[i].pattern.set(n, note, b + 1);
                for (int row = 0; row < e.kits[i].size(); ++row) {
                    Step hit{36, n % 4 ? 88 : 109, 60, bool(beats[i][b][row] & bit)};
                    if (row == drums::snare) hit.shift = 5;
                    if (b == 2 && n == 15 && row == drums::snare) hit.ratchets = i ? 2 : 3;
                    e.kits[i].lanes[row].pattern.set(n, hit, b + 1);
                }
            }
            e.tracks[i].endEdit(b + 1);
            e.tracks[2 + i].endEdit(b + 1);
        }
}

void preset(Engine& e, int track, int index) {
    static constexpr acid::Patch sounds[] = {
        {380,72,62,185,65,75,0,30,85,0, 0,0,8,50,20,0},
        {750,72,62,96,65,75,0,30,52,1, 0,0,8,50,20,0},
        {160,48,36,380,42,150,-5,50,82,1, 0,0,8,50,20,0},
        {1200,88,78,130,80,40,7,66,68,0, 0,0,8,50,20,0},
        {230,45,46,325,72,89,0,23,82,1, 78,18,-6,39,7,18},
        {880,68,45,256,51,124,3,18,65,0, 21,90,13,50,18,37},
        {450,83,75,117,86,38,0,60,74,1, 24,27,-21,23,42,23},
        {1200,47,19,400,43,145,0,22,55,1, 8,72,7,68,4,74},
        {3200,35,30,260,60,90,0,25,85,0, 0,0,8,50,18,0},
        {4800,45,40,200,65,60,0,20,88,0, 0,0,8,50,20,0},
        {2200,50,55,300,60,80,0,30,88,0, 0,0,8,50,15,20},
        {160,55,55,180,70,60,0,55,78,0, 0,0,8,50,16,0},
        {220,60,50,220,65,70,3,40,96,0, 0,0,8,50,17,10},
        {1500,75,85,260,50,125,0,60,75,0, 0,0,8,50,12,0}
    };
    static constexpr chip::Settings chipSounds[] = {
        {{1, 0, 0, 0, 15, 0, 1, 0}},
        {{1, 2, 0, 0, 25, 1, 1, 0}},
        {{1, 1, 0, 0, 35, 6, 2, 1}},
        {{1, 4, 1, 1, 35, 0, 1, 1}},
        {{1, 6, 0, 1, 60, 0, 1, 1}},
        {{1, 5, 0, 1, 80, 0, 1, 1}}
    };
    if (track < 0 || track >= 4 || index < 0 || index >= (track < 2 ? 14 : 4)) return;
    if (track < 2) {
        setPatch(e.bass[track].synth, sounds[index]);
        e.bass[track].chip.apply(index < 8 ? chip::Settings{} : chipSounds[index - 8]);
    } else {
        auto& kit = e.kits[track - 2];
        constexpr int transpose[] = {0, 2, -3, 5}, decay[] = {100, 60, 150, 85};
        for (int i = 0; i < kit.size(); ++i)
            kit.lanes[i].setTone({transpose[index], decay[index], kit.sound(i).level,
                                  0, index == 3 && kit.sampled(i)});
    }
}
}
