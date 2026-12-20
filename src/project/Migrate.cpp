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

// Version 8 adds optional per-track Crunch settings. Schema 9 keeps every
// other schema 8 rule, so the decoder enforces them after migration; this step
// removes later crunch and chip keys that schema 8 ignored and advances the version.
Json migrateV8toV9(Json document) {
    if (document.contains("mixer") && document["mixer"].is_object()) {
        auto& mixer = document["mixer"];
        if (mixer.contains("tracks") && mixer["tracks"].is_array())
            for (auto& track : mixer["tracks"])
                if (track.is_object()) track.erase("crunch");
    }
    if (document.contains("instruments") && document["instruments"].is_object())
        document["instruments"].erase("chip");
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
    check(supported, "Unsupported project version. Open this file with its original version of Natterjack.");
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
