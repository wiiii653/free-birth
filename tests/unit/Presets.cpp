#include "midi/Presets.h"
#include <doctest/doctest.h>
#include <fstream>
#include <random>

using namespace fb::midi;
namespace fs = std::filesystem;
namespace {
struct Library {
    fs::path dir = fs::temp_directory_path() / ("freebirth-midi-" + std::to_string(std::random_device{}()));
    fs::path file = dir / "MidiRoutes.json";
    fs::path backup = dir / "MidiRoutes.json.bak";
    Library() { REQUIRE(fs::create_directory(dir)); }
    ~Library() { std::error_code ec; fs::remove_all(dir,ec); }
    void write(const std::string& data) { std::ofstream(file,std::ios::binary) << data; }
};
}

TEST_CASE("MIDI presets keep disabled channels and offsets across launches without recalling clock") {
    Library lib;
    REQUIRE(loadPresets(lib.file).empty());
    Routing live;
    live.setOffset(-40);
    live.assign(0,16);
    live.assign(2,2);
    Presets presets{RoutePreset::capture("Studio",live,13|Output::clockBit)};
    live.setOffset(100);
    presets.push_back(RoutePreset::capture("Stage / \xce\x94",live,0));
    savePresets(lib.file,{},presets);
    const auto loaded = loadPresets(lib.file);
    REQUIRE(loaded == presets);
    CHECK(loaded[0].tracks == 13);
    CHECK(loaded[0].channels == std::array<int,4>{16,10,2,11});
    CHECK_FALSE(fs::exists(lib.backup));
    for (unsigned clock : {0u,Output::clockBit}) {
        for (const auto& saved : loaded) {
            Routing next;
            next.assign(3,16);
            unsigned selection = 15|clock;
            saved.recall(next,selection);
            CHECK(selection == (saved.tracks|clock));
            CHECK(RoutePreset::capture(saved.name,next,selection) == saved);
        }
    }
}

TEST_CASE("MIDI preset edits are atomic, backed up and protected against stale writers") {
    Library lib;
    const Presets initial{RoutePreset::capture("Original",{},15)};
    savePresets(lib.file,{},initial);
    Presets next = initial;
    next[0].name = "Renamed";
    next[0].offsetMs = 12;
    savePresets(lib.file,initial,next);
    CHECK(loadPresets(lib.backup) == initial);
    CHECK(loadPresets(lib.file) == next);
    CHECK_THROWS(savePresets(lib.file,initial,{}));
    CHECK(loadPresets(lib.backup) == initial);
    CHECK(loadPresets(lib.file) == next);
    savePresets(lib.file,next,{});
    CHECK(loadPresets(lib.file).empty());
    CHECK(loadPresets(lib.backup) == next);
    fs::remove(lib.backup);
    fs::create_directory(lib.backup);
    CHECK_THROWS(savePresets(lib.file,{},initial));
    CHECK(loadPresets(lib.file).empty());
}

TEST_CASE("MIDI preset loading rejects malformed, ambiguous and incompatible libraries") {
    Library lib;
    const std::string good = R"({"version":1,"presets":[{"name":"Rig","channels":[1,2,10,11],"tracks":15,"offsetMs":0}]})";
    lib.write(good);
    REQUIRE(loadPresets(lib.file).size() == 1);
    auto reject = [&](std::string key, std::string bad) {
        auto data = good;
        data.replace(data.find(key),key.size(),bad);
        lib.write(data);
        CHECK_THROWS(loadPresets(lib.file));
        CHECK_THROWS(savePresets(lib.file,{},{}));
        CHECK_FALSE(fs::exists(lib.backup));
        CHECK(fs::file_size(lib.file) == data.size());
    };
    for (auto v : {"2","true","1.0","4294967297","1,\"version\":1"})
        reject("\"version\":1",std::string("\"version\":")+v);
    for (auto v : {"1,2,2,11","1,0,10,11","1,2,10,17","1,2,3","false,2,10,11","1.5,2,10,11"})
        reject("1,2,10,11",v);
    for (auto v : {"-1","16","18446744073709551615","1.2"}) reject("15",v);
    for (auto v : {"101","-41","0,\"device\":1","0,\"clock\":true"})
        reject("\"offsetMs\":0",std::string("\"offsetMs\":")+v);
    for (auto v : {""," leading","trailing ","A\\nB","A\\u0000B","\\ud800"}) reject("Rig",v);
    reject("Rig",std::string(1,'\0'));
    reject("Rig",std::string(25,'a'));
    reject("Rig",std::string(1,char(0xff)));
    reject("Rig",std::string(97,'a'));
    reject("Rig",std::string(17000,'a'));
    reject("15","[[[[[[[[1]]]]]]]]");
    reject(good,"");
    reject(good,"{");
}

TEST_CASE("MIDI preset names and slot capacity are checked before replacement") {
    Library lib;
    Presets slots;
    for (size_t i = 0; i < presetLimit; ++i)
        slots.push_back(RoutePreset::capture(std::to_string(i),{},unsigned(i)));
    savePresets(lib.file,{},slots);
    REQUIRE(loadPresets(lib.file) == slots);
    Presets invalid = slots;
    invalid[1].name = invalid[0].name;
    CHECK_THROWS(savePresets(lib.file,slots,invalid));
    invalid[1].name = std::string(1,char(0xff));
    CHECK_THROWS_WITH(savePresets(lib.file,slots,invalid),"The preset name must be valid UTF-8.");
    invalid = slots;
    invalid.push_back(RoutePreset::capture("Overflow",{},1));
    CHECK_THROWS(savePresets(lib.file,slots,invalid));
    CHECK(loadPresets(lib.file) == slots);
    CHECK_FALSE(fs::exists(lib.backup));
}

TEST_CASE("MIDI recall cannot partially apply an invalid preset") {
    Routing live;
    live.assign(0,9);
    live.setOffset(23);
    unsigned selection = 17;
    const auto before = RoutePreset::capture("Current",live,selection);
    RoutePreset invalid{"Bad",{1,2,3,1},2,0};
    CHECK_THROWS(invalid.recall(live,selection));
    CHECK(RoutePreset::capture("Current",live,selection) == before);
    CHECK(selection == 17);
}

TEST_CASE("A 24-code-point MIDI name survives UTF-8 round trip and a 25th is refused") {
    Library lib;
    std::string name;
    for (int i = 0; i < 24; ++i) name += "\xf0\x9f\x8e\xb9";
    Presets saved{RoutePreset::capture(name,{},1)};
    savePresets(lib.file,{},saved);
    REQUIRE(loadPresets(lib.file) == saved);
    auto invalid = saved;
    invalid[0].name = std::string(24,'a') + "b";
    CHECK_THROWS(savePresets(lib.file,saved,invalid));
    CHECK(loadPresets(lib.file) == saved);
}
