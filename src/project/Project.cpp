#include "Project.h"
#include "AtomicFile.h"
#include <algorithm>
#include <cctype>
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
    const auto dir = file.parent_path() / "FreeBirth Samples";
    for (auto& s : samples) {
        if (!s.assigned()) continue;
        const auto path = dir / drums::Sample::filename(s.id);
        try {
            if (!fs::is_directory(fs::symlink_status(dir)) || !fs::is_regular_file(fs::symlink_status(path))) continue;
            const auto wav = drums::Sample::load(path);
            if (wav.id == s.id) s.audio = wav.audio;
        } catch (const std::runtime_error&) {} // Missing or damaged. Keep assignment for relink.
    }
}

Json encode(const Project& p) {
    Json j = {{"schemaVersion", 5}, {"appVersion", FREEBIRTH_VERSION},
              {"transport", {{"bpm", p.tempo}, {"swing", p.swing}, {"seed", p.seed}}}, {"routing", "stereo"},
              {"effects", {{"values", p.effects.values}, {"division", p.effects.division},
                           {"bypass", p.effects.bypass}}},
              {"automation", p.effects.lanes}, {"assetReferences", Json::array()},
              {"mixer", {{"masterDb", p.master}, {"mute", p.mute}}}};
    for (int i = 0; i < 2; ++i) references(j["assetReferences"], i, p.samples[i]);
    if (!j["assetReferences"].empty()) j["schemaVersion"] = 6;
    j["song"] = {{"enabled", p.song.enabled}, {"length", p.song.length}};
    for (auto& scene : p.song.scenes)
        j["song"]["scenes"].push_back({{"clips", scene.clips}, {"bars", scene.bars},
                                       {"steps", scene.duration}, {"carry", scene.carry}});
    j["midiCC"] = p.mapping.keys;
    j["sound"]["bus"] = p.effects.sound;
    for (const auto& patch : p.synths) {
        Json values = Json::array();
        for (int i = 0; i < acid::sub; ++i) values.push_back(int(patch[i]));
        Json layers = Json::array();
        for (int i = acid::sub; i < acid::count; ++i) layers.push_back(int(patch[i]));
        j["sound"]["voices"].push_back(std::move(layers));
        j["instruments"]["acid"].push_back(std::move(values));
    }
    for (const auto& kit : p.kits) {
        Json tones = Json::array();
        for (auto t : kit)
            tones.push_back(Json::array({t.pitch, t.decay, t.level, t.trim, t.reverse}));
        j["instruments"]["kits"].push_back(std::move(tones));
    }
    const bool expanded = p.tracks[0].voicing || p.tracks[1].voicing;
    if (expanded) j["schemaVersion"] = 7;
    for (const auto& t : p.tracks) {
        j["mixer"]["tracks"].push_back({{"gainDb", t.gain}, {"pan", t.pan}, {"mute", t.mute}, {"solo", t.solo}});
        Json track = {{"selected", t.selected}, {"resolution", t.resolution}};
        if (expanded) track["voicing"] = t.voicing;
        for (const auto& bank : t.banks) {
            Json slot = {{"length", bank.length}};
            for (const auto& lane : bank.lanes) {
                Json steps = Json::array();
                for (auto s : lane)
                    steps.push_back(Json::array({s.note, s.velocity, s.gate, s.enabled, s.accent, s.slide,
                                                 s.probability, s.ratchets, s.lockA, s.lockB, s.shift, s.protect}));
                slot["lanes"].push_back(std::move(steps));
            }
            track["banks"].push_back(std::move(slot));
        }
        j["patterns"].push_back(std::move(track));
    }
    return j;
}

Project decode(const Json& j) {
    const bool expanded = j.at("schemaVersion") == 7;
    const bool sampler = expanded || j.at("schemaVersion") == 6;
    const bool sound = sampler || j.at("schemaVersion") == 5;
    const bool live = sound || j.at("schemaVersion") == 4;
    const bool legacy = j.at("schemaVersion") == 1;
    check(j.at("schemaVersion").is_number_integer() && (live || legacy || j.at("schemaVersion") == 2 || j.at("schemaVersion") == 3),
          "Unsupported project version. Open this file with its original version of FreeBirth.");
    const auto& version = j.at("appVersion");
    check(version.is_string() && !version.get_ref<const std::string&>().empty()
          && version.get_ref<const std::string&>().size() <= 64, "Invalid application version.");
    check(j.at("routing") == "stereo", "Unsupported routing.");
    Project p;
    const auto& refs = j.at("assetReferences");
    if (sampler) {
        check(expanded || !refs.empty(), "Sample project needs assignments.");
        readReferences(refs, p.samples.data(), 2);
    } else check(refs == Json::array(), "Unexpected assets in legacy project.");
    for (auto& patch : p.synths)
        for (int i = acid::sub; i < acid::count; ++i) patch[i] = acid::ranges[i].initial;
    if (sound) {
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
    }
    if (live || j.at("schemaVersion") == 3) {
        const auto& song = j.at("song");
        p.song.enabled = song.at("enabled").get<bool>();
        p.song.length = number(song.at("length"), 1, Song::capacity);
        arraySize(song.at("scenes"), Song::capacity);
        for (int i = 0; i < Song::capacity; ++i) {
            auto& data = song.at("scenes")[i];
            auto& scene = p.song.scenes[i];
            scene.bars = number(data.at("bars"), 1, 8);
            if (live) {
                scene.duration = number(data.at("steps"), 0, 128);
                scene.carry = data.at("carry").get<bool>();
            }
            arraySize(data.at("clips"), 4);
            for (int k = 0; k < 4; ++k)
                scene.clips[k] = number(data.at("clips")[k], 0, Scene::rest);
        }
        const auto& cc = j.at("midiCC");
        arraySize(cc, midi::Mapping::targets);
        std::set<int> used;
        for (int i = 0; i < midi::Mapping::targets; ++i) {
            const auto key = number(cc[i], -1, 2047);
            check(key == -1 || used.insert(key).second, "Duplicate MIDI assignment.");
            p.mapping.keys[i] = key;
        }
    }
    if (legacy) {
        check(j.at("effects") == Json::array() && j.at("automation") == Json::array(),
              "Unexpected effect data in a version 1 file.");
    } else {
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
    arraySize(mixer.at("tracks"), 4);
    arraySize(j.at("patterns"), 4);
    for (int i = 0; i < 4; ++i) {
        auto& t = p.tracks[i];
        const auto& m = mixer.at("tracks")[i];
        t.gain = number(m.at("gainDb"), -60, 6);
        t.pan = number(m.at("pan"), -100, 100);
        t.mute = m.at("mute").get<bool>();
        t.solo = m.at("solo").get<bool>();
        const auto& pat = j.at("patterns")[i];
        if (expanded) t.voicing = number(pat.at("voicing"),0,i < 2 ? Poly::solo : Poly::mono);
        if (live) t.resolution = number(pat.at("resolution"), 0, 3);
        t.selected = number(pat.at("selected"), 0, Pattern::slots - 1);
        const auto& banks = pat.at("banks");
        arraySize(banks, Pattern::slots);
        for (int b = 0; b < Pattern::slots; ++b) {
            auto& bank = t.banks[b];
            bank.length = number(banks[b].at("length"), 1, Pattern::capacity);
            const auto& lanes = banks[b].at("lanes");
            arraySize(lanes, t.voicing ? Poly::count : laneCounts[i]);
            for (const auto& lane : lanes) {
                arraySize(lane, Pattern::capacity);
                auto& row = bank.lanes.emplace_back();
                int col = 0;
                for (const auto& s : lane) {
                    arraySize(s, legacy ? 6 : live ? 12 : 10);
                    auto& step = row[col++];
                    step = {number(s[0], Pattern::minNote, Pattern::maxNote),
                            number(s[1], 1, 127), number(s[2], 1, 100),
                            s[3].get<bool>(), s[4].get<bool>(), s[5].get<bool>()};
                    if (live) {
                        step.shift = number(s[10], -12, 12);
                        step.protect = s[11].get<bool>();
                    }
                    if (!legacy) {
                        step.probability = number(s[6], 0, 100);
                        step.ratchets = number(s[7], 1, 4);
                        step.lockA = number(s[8], -1, 100);
                        step.lockB = number(s[9], -1, 100);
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
    for (int i = 0; i < 4; ++i) {
        check(tracks[i].selected >= 0 && tracks[i].selected < Pattern::slots, "Invalid selected bank.");
        const int mode = tracks[i].voicing;
        check(mode >= 0 && mode <= (i < 2 ? Poly::solo : Poly::mono), "Invalid voice mode.");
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
        for (int b = 0; b < Pattern::slots; ++b) {
            t.lengths[b].store(c.banks[b].length);
            const auto& lanes = c.banks[b].lanes;
            for (int k = 0; k < (i < 2 ? Poly::count : laneCounts[i]); ++k) {
                auto& pattern = i < 2 ? e.bass[i].lane(k) : e.kits[i - 2].lanes[k].pattern;
                for (int s = 0; s < Pattern::capacity; ++s)
                    pattern.set(s, k < int(lanes.size()) ? lanes[k][s] : Step{}, b);
            }
        }
    }
}

static Json readDocument(const std::filesystem::path& file) {
    std::ifstream input(file, std::ios::binary | std::ios::ate);
    const auto size = input.tellg();
    check(size > 0, "Cannot read project or file is empty.");
    check(size <= 1024 * 1024, "Project exceeds 1 MiB.");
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
        throw std::runtime_error(std::string("Invalid FreeBirth project. ") + error.what());
    }
}

static void saveDocument(const Json& document, const std::filesystem::path& file) {
    const auto data = document.dump();
    check(data.size() <= 1024 * 1024, "Project exceeds 1 MiB.");
    AtomicFile output(file);
    output.write(data.data(), data.size());
    output.commit(true);
}

Project Project::load(const std::filesystem::path& file) {
    try {
        auto state = decode(readDocument(file));
        for (auto& kit : state.samples) resolve(file, kit);
        return state;
    } catch (const Json::exception& error) {
        throw std::runtime_error(std::string("Invalid FreeBirth project. ") + error.what());
    }
}

bool Project::missing() const {
    for (const auto& kit : samples)
        for (const auto& s : kit) if (s.missing()) return true;
    return false;
}

void Project::save(const std::filesystem::path& file) const {
    const auto document = encode(*this);
    decode(document);
    for (const auto& kit : samples)
        for (const auto& s : kit) s.collect(file.parent_path() / "FreeBirth Samples");
    saveDocument(document, file);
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
    auto result = readPreset(readDocument(file), rows);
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
        s.collect(file.parent_path() / "FreeBirth Samples");
    }
    saveDocument(doc, file);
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
        for (int b = 0; b < 3; ++b)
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
        {1200,47,19,400,43,145,0,22,55,1, 8,72,7,68,4,74}
    };
    if (track < 0 || track >= 4 || index < 0 || index >= (track < 2 ? 8 : 4)) return;
    if (track < 2) {
        setPatch(e.bass[track].synth, sounds[index]);
    } else {
        auto& kit = e.kits[track - 2];
        constexpr int transpose[] = {0, 2, -3, 5}, decay[] = {100, 60, 150, 85};
        for (int i = 0; i < kit.size(); ++i)
            kit.lanes[i].setTone({transpose[index], decay[index], kit.sound(i).level,
                                  0, index == 3 && kit.sampled(i)});
    }
}
}
