#include "Project.h"
#include "AtomicFile.h"
#include <fstream>
#include <set>
#include <nlohmann/json.hpp>

namespace fb {
namespace {
using Json = nlohmann::json;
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

Json encode(const Project& p) {
    Json j = {{"schemaVersion", 3}, {"appVersion", FREEBIRTH_VERSION},
              {"transport", {{"bpm", p.tempo}, {"swing", p.swing}, {"seed", p.seed}}}, {"routing", "stereo"},
              {"effects", {{"values", p.effects.values}, {"division", p.effects.division},
                           {"bypass", p.effects.bypass}}},
              {"automation", p.effects.lanes}, {"assetReferences", Json::array()},
              {"mixer", {{"masterDb", p.master}, {"mute", p.mute}}}};
    j["song"] = {{"enabled", p.song.enabled}, {"length", p.song.length}};
    for (auto& scene : p.song.scenes)
        j["song"]["scenes"].push_back({{"clips", scene.clips}, {"bars", scene.bars}});
    j["midiCC"] = p.mapping.keys;
    for (const auto& patch : p.synths) {
        Json values = Json::array();
        for (double value : patch) values.push_back(int(value));
        j["instruments"]["acid"].push_back(std::move(values));
    }
    for (const auto& kit : p.kits) {
        Json tones = Json::array();
        for (auto t : kit)
            tones.push_back(Json::array({t.pitch, t.decay, t.level, t.trim, t.reverse}));
        j["instruments"]["kits"].push_back(std::move(tones));
    }
    for (const auto& t : p.tracks) {
        j["mixer"]["tracks"].push_back({{"gainDb", t.gain}, {"pan", t.pan}, {"mute", t.mute}, {"solo", t.solo}});
        Json track = {{"selected", t.selected}};
        for (const auto& bank : t.banks) {
            Json slot = {{"length", bank.length}};
            for (const auto& lane : bank.lanes) {
                Json steps = Json::array();
                for (auto s : lane)
                    steps.push_back(Json::array({s.note, s.velocity, s.gate, s.enabled, s.accent, s.slide,
                                                 s.probability, s.ratchets, s.lockA, s.lockB}));
                slot["lanes"].push_back(std::move(steps));
            }
            track["banks"].push_back(std::move(slot));
        }
        j["patterns"].push_back(std::move(track));
    }
    return j;
}

Project decode(const Json& j) {
    const bool legacy = j.at("schemaVersion") == 1;
    check(j.at("schemaVersion").is_number_integer() && (legacy || j.at("schemaVersion") == 2 || j.at("schemaVersion") == 3),
          "Unsupported project version. Open this file with its original version of FreeBirth.");
    const auto& version = j.at("appVersion");
    check(version.is_string() && !version.get_ref<const std::string&>().empty()
          && version.get_ref<const std::string&>().size() <= 64, "Invalid application version.");
    check(j.at("routing") == "stereo", "Unsupported routing.");
    check(j.at("assetReferences") == Json::array(), "External assets are unsupported.");
    Project p;
    if (j.at("schemaVersion") == 3) {
        const auto& song = j.at("song");
        p.song.enabled = song.at("enabled").get<bool>();
        p.song.length = number(song.at("length"), 1, Song::capacity);
        arraySize(song.at("scenes"), Song::capacity);
        for (int i = 0; i < Song::capacity; ++i) {
            auto& data = song.at("scenes")[i];
            auto& scene = p.song.scenes[i];
            scene.bars = number(data.at("bars"), 1, 8);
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
        arraySize(synths[i], acid::count);
        for (int a = 0; a < acid::count; ++a) {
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
        t.selected = number(pat.at("selected"), 0, Pattern::slots - 1);
        const auto& banks = pat.at("banks");
        arraySize(banks, Pattern::slots);
        for (int b = 0; b < Pattern::slots; ++b) {
            auto& bank = t.banks[b];
            bank.length = number(banks[b].at("length"), 1, Pattern::capacity);
            const auto& lanes = banks[b].at("lanes");
            arraySize(lanes, laneCounts[i]);
            for (const auto& lane : lanes) {
                arraySize(lane, Pattern::capacity);
                auto& row = bank.lanes.emplace_back();
                int col = 0;
                for (const auto& s : lane) {
                    arraySize(s, legacy ? 6 : 10);
                    auto& step = row[col++];
                    step = {number(s[0], Pattern::minNote, Pattern::maxNote),
                            number(s[1], 1, 127), number(s[2], 1, 100),
                            s[3].get<bool>(), s[4].get<bool>(), s[5].get<bool>()};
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
        p.synths[i] = e.bass[i].synth.read();
        check(e.kits[i].size() == laneCounts[i + 2], "Kit layout differs from the project schema.");
        for (int k = 0; k < e.kits[i].size(); ++k)
            p.kits[i].push_back(e.kits[i].lanes[k].tone());
    }
    for (int i = 0; i < 4; ++i) {
        const auto& t = e.tracks[i];
        auto& c = p.tracks[i];
        c.selected = t.selected();
        c.gain = t.gain.load();
        c.pan = t.pan.load();
        c.mute = t.muted.load();
        c.solo = t.solo.load();
        for (int b = 0; b < Pattern::slots; ++b) {
            auto& bank = c.banks[b];
            bank.length = t.lengths[b].load();
            bank.lanes.resize(laneCounts[i]);
            for (int k = 0; k < laneCounts[i]; ++k) {
                const auto& pattern = i < 2 ? e.bass[i].pattern : e.kits[i - 2].lanes[k].pattern;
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
        for (auto& bank : tracks[i].banks) {
            check(bank.length >= 1 && bank.length <= Pattern::capacity, "Invalid pattern length.");
            check(bank.lanes.size() == size_t(laneCounts[i]), "Incomplete bank.");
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
        setPatch(e.bass[i].synth, synths[i]);
        for (int k = 0; k < e.kits[i].size(); ++k)
            e.kits[i].lanes[k].setTone(kits[i][k]);
    }
    for (int i = 0; i < 4; ++i) {
        const auto& c = tracks[i];
        auto& t = e.tracks[i];
        e.selectSlot(i, c.selected);
        t.gain.store(c.gain);
        t.pan.store(c.pan);
        t.muted.store(c.mute);
        t.solo.store(c.solo);
        for (int b = 0; b < Pattern::slots; ++b) {
            t.lengths[b].store(c.banks[b].length);
            for (int k = 0; k < laneCounts[i]; ++k) {
                auto& pattern = i < 2 ? e.bass[i].pattern : e.kits[i - 2].lanes[k].pattern;
                for (int s = 0; s < Pattern::capacity; ++s)
                    pattern.set(s, c.banks[b].lanes[k][s], b);
            }
        }
    }
}

Project Project::load(const std::filesystem::path& file) {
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
        return decode(Json::parse(data, [&](int depth, Json::parse_event_t event, Json& value) {
            check(depth <= 16, "Excessive project nesting.");
            if (event == Json::parse_event_t::object_start) keys.emplace_back();
            if (event == Json::parse_event_t::object_end) keys.pop_back();
            if (event == Json::parse_event_t::key)
                check(keys.back().insert(value.get<std::string>()).second, "Duplicate project field.");
            return true;
        }));
    } catch (const Json::exception& error) {
        throw std::runtime_error(std::string("Invalid FreeBirth project. ") + error.what());
    }
}

void Project::save(const std::filesystem::path& file) const {
    const auto document = encode(*this);
    decode(document); // Never replace a good file with a snapshot that cannot reopen.
    const auto data = document.dump();
    AtomicFile output(file);
    output.write(data.data(), data.size());
    output.commit(true);
}

void preset(Engine& e, int track, int index) {
    static constexpr acid::Patch sounds[] = {
        {380,72,62,185,65,75,0,30,85,0}, {750,72,62,96,65,75,0,30,52,1},
        {160,48,36,380,42,150,-5,50,82,1}, {1200,88,78,130,80,40,7,66,68,0}
    };
    if (track < 0 || track >= 4 || index < 0 || index >= 4) return;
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
