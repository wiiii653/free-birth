#include "Migrate.h"
#include "Project.h"
#include "sequencer/Poly.h"

namespace fb {
namespace {
using Json = nlohmann::json;
constexpr int laneCounts[] = {1, 1, drums::Machine::laneCount(drums::Kit::round),
                              drums::Machine::laneCount(drums::Kit::punch)};

void check(bool valid, const char* message) {
    if (!valid) throw std::runtime_error(message);
}

void arraySize(const Json& value, size_t expected) {
    check(value.is_array() && value.size() == expected,
          "Wrong number of tracks, patterns, rows or steps.");
}

int number(const Json& value, int lo, int hi) {
    if (value.is_number_unsigned())
        check(value.get<uint64_t>() <= uint64_t(hi), "Out of range project integer.");
    check(value.is_number_integer() && value >= lo && value <= hi, "Invalid project parameter.");
    return value.get<int>();
}

void checkEmptyReferences(const Json& document) {
    check(document.at("assetReferences") == Json::array(), "Unexpected assets in legacy project.");
}

Json defaultEffects() {
    Json values = Json::array();
    for (int i = 0; i < fx::count; ++i) values.push_back(fx::ranges[i].initial);
    return Json{{"division", 3}, {"bypass", false}, {"values", std::move(values)}};
}

Json defaultAutomation() {
    Json lanes = Json::array();
    for (int i = 0; i < fx::count; ++i) {
        Json lane = Json::array();
        for (int s = 0; s < Clock::steps; ++s) lane.push_back(fx::manual);
        lanes.push_back(std::move(lane));
    }
    return lanes;
}

Json defaultMidiCC() {
    Json keys = Json::array();
    for (int i = 0; i < midi::Mapping::targets; ++i) keys.push_back(-1);
    return keys;
}

Json defaultSong() {
    Json scenes = Json::array();
    for (int i = 0; i < 16; ++i)
        scenes.push_back(Json{{"bars", 1}, {"clips", Json::array({0, 0, 0, 0})}});
    return Json{{"enabled", false}, {"length", 4}, {"scenes", std::move(scenes)}};
}

Json defaultSound() {
    Json bus = Json::array();
    for (int i = 0; i < fx::bus::count; ++i) bus.push_back(fx::bus::specs[i].initial);
    Json voices = Json::array();
    for (int t = 0; t < 2; ++t) {
        Json voice = Json::array();
        for (int k = acid::sub; k < acid::count; ++k) voice.push_back(acid::ranges[k].initial);
        voices.push_back(std::move(voice));
    }
    return Json{{"bus", std::move(bus)}, {"voices", std::move(voices)}};
}

// Version 1 adds swing, seed, effect defaults, automation defaults and the
// four schema 2 step fields.
Json migrateV1toV2(Json document) {
    checkEmptyReferences(document);
    check(document.at("effects") == Json::array() && document.at("automation") == Json::array(),
          "Unexpected effect data in a version 1 file.");
    Json bpm = document.at("transport").at("bpm");
    document["transport"] = Json{{"bpm", std::move(bpm)}, {"swing", 50}, {"seed", 338}};
    document["effects"] = defaultEffects();
    document["automation"] = defaultAutomation();
    auto& patterns = document.at("patterns");
    arraySize(patterns, 4);
    for (int track = 0; track < 4; ++track) {
        auto& pattern = patterns[track];
        auto& banks = pattern.at("banks");
        arraySize(banks, 4);
        const int rows = laneCounts[track];
        for (int b = 0; b < 4; ++b) {
            auto& bank = banks[b];
            (void)bank.at("length");
            auto& lanes = bank.at("lanes");
            arraySize(lanes, rows);
            for (int r = 0; r < rows; ++r) {
                auto& lane = lanes[r];
                arraySize(lane, Pattern::capacity);
                for (auto& step : lane) {
                    check(step.is_array() && step.size() == 6,
                          "Wrong number of tracks, patterns, rows or steps.");
                    step.push_back(100);
                    step.push_back(1);
                    step.push_back(-1);
                    step.push_back(-1);
                }
            }
        }
    }
    document["schemaVersion"] = 2;
    return document;
}

// Version 2 adds the default song and MIDI mapping, replacing anything a
// version 2 file carried under those ignored keys.
Json migrateV2toV3(Json document) {
    checkEmptyReferences(document);
    document["song"] = defaultSong();
    document["midiCC"] = defaultMidiCC();
    document["schemaVersion"] = 3;
    return document;
}

// Version 3 adds launch timing, groove and resolution. Version 3 files have no
// scene steps/carry, track resolution or step shift/protection, so defaults
// replace any keys they carried.
Json migrateV3toV4(Json document) {
    checkEmptyReferences(document);
    auto& song = document.at("song");
    auto& scenes = song.at("scenes");
    arraySize(scenes, 16);
    for (auto& scene : scenes) {
        (void)scene.at("bars");
        scene["steps"] = 0;
        scene["carry"] = false;
    }
    auto& patterns = document.at("patterns");
    arraySize(patterns, 4);
    for (int track = 0; track < 4; ++track) {
        auto& pattern = patterns[track];
        (void)pattern.at("selected");
        pattern["resolution"] = 0;
        auto& banks = pattern.at("banks");
        arraySize(banks, 4);
        const int rows = laneCounts[track];
        for (int b = 0; b < 4; ++b) {
            auto& bank = banks[b];
            (void)bank.at("length");
            auto& lanes = bank.at("lanes");
            arraySize(lanes, rows);
            for (int r = 0; r < rows; ++r) {
                auto& lane = lanes[r];
                arraySize(lane, Pattern::capacity);
                for (auto& step : lane) {
                    check(step.is_array() && step.size() == 10,
                          "Wrong number of tracks, patterns, rows or steps.");
                    step.push_back(0);
                    step.push_back(false);
                }
            }
        }
    }
    document["schemaVersion"] = 4;
    return document;
}

// Version 4 adds sound layers and bus controls with neutral defaults.
Json migrateV4toV5(Json document) {
    checkEmptyReferences(document);
    document["sound"] = defaultSound();
    document["schemaVersion"] = 5;
    return document;
}

// Version 5 has no samples; schema 6 requires at least one assignment. A
// migrated version 5 project is allowed to reach schema 7 with none, as
// schema 7 permits empty references.
Json migrateV5toV6(Json document) {
    checkEmptyReferences(document);
    document["schemaVersion"] = 6;
    return document;
}

// Version 6 adds voicing. Version 6 files ignored voicing, so always reset it.
Json migrateV6toV7(Json document) {
    auto& patterns = document.at("patterns");
    arraySize(patterns, 4);
    for (auto& pattern : patterns) {
        (void)pattern.at("selected");
        pattern["voicing"] = 0;
    }
    document["schemaVersion"] = 7;
    return document;
}

// Version 7 adds pattern pages, long songs, step locks and track sends. Apply
// the version 7 limits before converting rest clips and expanding banks, and
// drop later send keys that version 7 ignored.
Json migrateV7toV8(Json document) {
    auto& song = document.at("song");
    (void)song.at("enabled").get<bool>();
    number(song.at("length"), 1, 16);
    auto& scenes = song.at("scenes");
    arraySize(scenes, 16);
    for (auto& scene : scenes) {
        number(scene.at("bars"), 1, 8);
        number(scene.at("steps"), 0, 128);
        (void)scene.at("carry").get<bool>();
        auto& clips = scene.at("clips");
        arraySize(clips, 4);
        for (int k = 0; k < 4; ++k) {
            const int clip = number(clips[k], 0, 4);
            if (clip == 4) clips[k] = -1;
        }
    }
    auto& patterns = document.at("patterns");
    arraySize(patterns, 4);
    for (int track = 0; track < 4; ++track) {
        auto& pattern = patterns[track];
        const int voicing = number(pattern.at("voicing"), 0, track < 2 ? Poly::solo : Poly::mono);
        number(pattern.at("resolution"), 0, 3);
        number(pattern.at("selected"), 0, 3);
        auto& banks = pattern.at("banks");
        arraySize(banks, 4);
        const int rows = voicing ? Poly::count : laneCounts[track];
        for (int b = 0; b < 4; ++b) {
            auto& bank = banks[b];
            check(bank.is_object(), "Invalid pattern entry.");
            number(bank.at("length"), 1, Pattern::capacity);
            auto& lanes = bank.at("lanes");
            arraySize(lanes, rows);
            for (int r = 0; r < rows; ++r) {
                auto& lane = lanes[r];
                arraySize(lane, Pattern::capacity);
                for (const auto& step : lane)
                    check(step.is_array() && step.size() == 12,
                          "Wrong number of tracks, patterns, rows or steps.");
            }
        }
        Json expanded = Json::array();
        for (int b = 0; b < 4; ++b) expanded.push_back(std::move(banks[b]));
        for (int b = 4; b < Pattern::slots; ++b) expanded.push_back(nullptr);
        pattern["banks"] = std::move(expanded);
    }
    if (document.contains("mixer") && document["mixer"].is_object()) {
        auto& mixer = document["mixer"];
        if (mixer.contains("tracks") && mixer["tracks"].is_array())
            for (auto& track : mixer["tracks"])
                if (track.is_object()) {
                    track.erase("delaySend");
                    track.erase("reverbSend");
                }
    }
    document["schemaVersion"] = 8;
    return document;
}

void checkReferencesSchema8(const Json& refs) {
    check(refs.is_array() && refs.size() <= size_t(2 * drums::rows), "Invalid sample list.");
    bool assigned[2][drums::rows]{};
    for (const auto& entry : refs) {
        const int kit = number(entry.at("kit"), 0, 1);
        const int row = number(entry.at("row"), 0, laneCounts[kit + 2] - 1);
        check(!assigned[kit][row] &&
              (entry.at("id").is_number_unsigned() ||
               (entry.at("id").is_number_integer() && entry.at("id") > 0)),
              "Invalid or duplicate sample.");
        assigned[kit][row] = true;
        const auto id = entry.at("id").get<std::uint64_t>();
        const auto name = entry.at("name").get<std::string>();
        check(id && !name.empty() && name.size() <= 255
              && name.find_first_of("\r\n\0", 0, 3) == name.npos,
              "Invalid sample name or key.");
        const int start = number(entry.at("start"), 0, 9999);
        number(entry.at("end"), start + 1, 10000);
        number(entry.at("attack"), 1, 500);
        number(entry.at("fade"), 1, 1000);
        number(entry.at("gain"), -36, 12);
        (void)entry.at("normalize").get<bool>();
    }
}

// Version 8 adds optional per-track Crunch settings. Validate schema 8's own
// rules and remove later crunch keys that schema 8 ignored.
Json migrateV8toV9(Json document) {
    checkReferencesSchema8(document.at("assetReferences"));
    const auto& bus = document.at("sound").at("bus");
    arraySize(bus, fx::bus::count);
    for (int i = 0; i < fx::bus::count; ++i) {
        const auto& spec = fx::bus::specs[size_t(i)];
        number(bus[size_t(i)], spec.low, spec.high);
    }
    const auto& voices = document.at("sound").at("voices");
    arraySize(voices, 2);
    for (int i = 0; i < 2; ++i) {
        arraySize(voices[size_t(i)], acid::count - acid::sub);
        for (int k = acid::sub; k < acid::count; ++k) {
            const auto& spec = acid::ranges[size_t(k)];
            number(voices[size_t(i)][size_t(k - acid::sub)], spec.low, spec.high);
        }
    }
    const auto& song = document.at("song");
    (void)song.at("enabled").get<bool>();
    const int songLength = number(song.at("length"), 1, Song::capacity);
    const auto& scenes = song.at("scenes");
    check(scenes.is_array() && scenes.size() >= 16 && scenes.size() <= size_t(Song::capacity),
          "Wrong number of tracks, patterns, rows or steps.");
    check(songLength <= int(scenes.size()), "Invalid song length.");
    for (const auto& data : scenes) {
        number(data.at("bars"), 1, 8);
        number(data.at("steps"), 0, 128);
        (void)data.at("carry").get<bool>();
        arraySize(data.at("clips"), 4);
        for (int k = 0; k < 4; ++k)
            number(data.at("clips")[size_t(k)], -1, Pattern::slots - 1);
    }
    const auto& cc = document.at("midiCC");
    arraySize(cc, midi::Mapping::targets);
    bool usedKeys[2049]{};
    for (int i = 0; i < midi::Mapping::targets; ++i) {
        const int key = number(cc[size_t(i)], -1, 2047);
        check(key == -1 || !usedKeys[key + 1], "Duplicate MIDI assignment.");
        if (key != -1) usedKeys[key + 1] = true;
    }
    const auto& transport = document.at("transport");
    number(transport.at("swing"), 50, 75);
    number(transport.at("seed"), 1, 99999);
    const auto& settings = document.at("effects");
    const auto& lanes = document.at("automation");
    number(settings.at("division"), 1, 4);
    (void)settings.at("bypass").get<bool>();
    arraySize(settings.at("values"), fx::count);
    arraySize(lanes, fx::count);
    for (int i = 0; i < fx::count; ++i) {
        const auto& range = fx::ranges[size_t(i)];
        number(settings.at("values")[size_t(i)], range.low, range.high);
        arraySize(lanes[size_t(i)], Clock::steps);
        for (int s = 0; s < Clock::steps; ++s) {
            const int value = number(lanes[size_t(i)][size_t(s)], fx::manual, range.high);
            check(value == fx::manual || value >= range.low, "Invalid automation point.");
        }
    }
    const auto& mixer = document.at("mixer");
    number(transport.at("bpm"), Clock::minBpm, Clock::maxBpm);
    number(mixer.at("masterDb"), Engine::minGain, Engine::maxGain);
    (void)mixer.at("mute").get<bool>();
    const auto& instruments = document.at("instruments");
    const auto& synths = instruments.at("acid");
    const auto& kits = instruments.at("kits");
    arraySize(synths, 2);
    arraySize(kits, 2);
    for (int i = 0; i < 2; ++i) {
        arraySize(synths[size_t(i)], acid::sub);
        for (int a = 0; a < acid::sub; ++a) {
            const auto& range = acid::ranges[size_t(a)];
            number(synths[size_t(i)][size_t(a)], range.low, range.high);
        }
        arraySize(kits[size_t(i)], laneCounts[i + 2]);
        for (const auto& tone : kits[size_t(i)]) {
            arraySize(tone, 5);
            number(tone[0], -12, 12);
            number(tone[1], 20, 200);
            number(tone[2], 0, 100);
            number(tone[3], 0, 90);
            (void)tone[4].get<bool>();
        }
    }
    arraySize(mixer.at("tracks"), 4);
    arraySize(document.at("patterns"), 4);
    for (int i = 0; i < 4; ++i) {
        const auto& m = mixer.at("tracks")[size_t(i)];
        number(m.at("gainDb"), -60, 6);
        number(m.at("pan"), -100, 100);
        (void)m.at("mute").get<bool>();
        (void)m.at("solo").get<bool>();
        if (m.contains("delaySend")) number(m.at("delaySend"), 0, 100);
        if (m.contains("reverbSend")) number(m.at("reverbSend"), 0, 100);
        const auto& pat = document.at("patterns")[size_t(i)];
        const int voicing = number(pat.at("voicing"), 0, i < 2 ? Poly::solo : Poly::mono);
        number(pat.at("resolution"), 0, 3);
        number(pat.at("selected"), 0, Pattern::slots - 1);
        const auto& banks = pat.at("banks");
        arraySize(banks, Pattern::slots);
        const int rows = voicing ? Poly::count : laneCounts[i];
        for (int b = 0; b < Pattern::slots; ++b) {
            const auto& bank = banks[size_t(b)];
            if (bank.is_null()) continue;
            check(bank.is_object(), "Invalid pattern entry.");
            number(bank.at("length"), 1, Pattern::capacity);
            const auto& laneRows = bank.at("lanes");
            arraySize(laneRows, rows);
            for (const auto& lane : laneRows) {
                arraySize(lane, Pattern::capacity);
                for (const auto& s : lane) {
                    const size_t full = i < 2 ? 15 : 13;
                    check(s.is_array() && (s.size() == 12 || s.size() == full),
                          "Wrong number of tracks, patterns, rows or steps.");
                    const bool longStep = s.size() == full;
                    number(s[0], Pattern::minNote, Pattern::maxNote);
                    number(s[1], 1, 127);
                    number(s[2], 1, 100);
                    (void)s[3].get<bool>();
                    (void)s[4].get<bool>();
                    (void)s[5].get<bool>();
                    number(s[6], 0, 100);
                    number(s[7], 1, 4);
                    number(s[8], -1, 100);
                    number(s[9], -1, 100);
                    number(s[10], -12, 12);
                    (void)s[11].get<bool>();
                    if (longStep) {
                        number(s[12], -1, 100);
                        if (i < 2) {
                            number(s[13], -1, 100);
                            number(s[14], -1, 100);
                        }
                    }
                }
            }
        }
    }
    if (document.contains("mixer") && document["mixer"].is_object()) {
        auto& mix = document["mixer"];
        if (mix.contains("tracks") && mix["tracks"].is_array())
            for (auto& track : mix["tracks"])
                if (track.is_object()) track.erase("crunch");
    }
    document["schemaVersion"] = 9;
    return document;
}
}

Json migrateProject(Json document) {
    const auto& numberVersion = document.at("schemaVersion");
    const bool supported = numberVersion.is_number_unsigned()
        ? numberVersion.get<uint64_t>() >= 1 && numberVersion.get<uint64_t>() <= 9
        : numberVersion.is_number_integer() && numberVersion.get<int64_t>() >= 1
            && numberVersion.get<int64_t>() <= 9;
    check(supported, "Unsupported project version. Open this file with its original version of FreeBirth.");
    const int schema = numberVersion.get<int>();
    const auto& version = document.at("appVersion");
    check(version.is_string() && !version.get_ref<const std::string&>().empty()
          && version.get_ref<const std::string&>().size() <= 64, "Invalid application version.");
    check(document.at("routing") == "stereo", "Unsupported routing.");
    if (schema == 6) {
        const auto& references = document.at("assetReferences");
        check(!references.empty(), "Sample project needs assignments.");
    }
    switch (schema) {
        case 1:
            document = migrateV1toV2(std::move(document));
            [[fallthrough]];
        case 2:
            document = migrateV2toV3(std::move(document));
            [[fallthrough]];
        case 3:
            document = migrateV3toV4(std::move(document));
            [[fallthrough]];
        case 4:
            document = migrateV4toV5(std::move(document));
            [[fallthrough]];
        case 5:
            document = migrateV5toV6(std::move(document));
            [[fallthrough]];
        case 6:
            document = migrateV6toV7(std::move(document));
            [[fallthrough]];
        case 7:
            document = migrateV7toV8(std::move(document));
            [[fallthrough]];
        case 8:
            document = migrateV8toV9(std::move(document));
            [[fallthrough]];
        case 9:
            break;
    }
    return document;
}
}
