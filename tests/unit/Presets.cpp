#include "midi/Presets.h"
#include <doctest/doctest.h>
#include <fstream>
#include <random>

using namespace fb::midi;
namespace fs = std::filesystem;
namespace {
struct Library {
    fs::path dir = fs::temp_directory_path() / ("natterjack-midi-" + std::to_string(std::random_device{}()));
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

TEST_CASE("Portable routing preview reserves incoming names and repeated imports skip exact copies") {
    Library lib;
    const auto file = lib.dir / "Stage.fbroutes";
    const Presets local{RoutePreset::capture("Rig",{},15),RoutePreset::capture("Old",{},7)};
    const Presets incoming{RoutePreset::capture("Rig",{},5|Output::clockBit),
                           RoutePreset::capture("Rig (2)",{},2),local[1]};
    savePresets(lib.file,{},local);
    exportPresets(file,incoming);
    const auto plan = previewPresets(file,local);
    REQUIRE(plan.additions.size() == 2);
    CHECK(plan.additions.front().name == "Rig (3)");
    CHECK(plan.additions.front().tracks == 5);
    CHECK(plan.additions.back() == incoming[1]);
    CHECK(plan.skipped == 1);
    CHECK(plan.renamed == 1);
    CHECK(loadPresets(lib.file) == local);
    CHECK_FALSE(fs::exists(lib.backup));
    auto next = local;
    next.insert(next.end(),plan.additions.begin(),plan.additions.end());
    savePresets(lib.file,local,next);
    CHECK(loadPresets(lib.backup) == local);
    const auto again = previewPresets(file,loadPresets(lib.file));
    CHECK(again.additions.empty());
    CHECK(again.skipped == 3);
}

TEST_CASE("Portable routing does not split UTF-8 names when numbering conflicts") {
    Library lib;
    std::string prefix;
    for (int i=0;i<20;++i) prefix += "\xf0\x9f\x8e\xb9";
    Presets local{RoutePreset::capture(prefix+"live",{},1)};
    for (int i=2;i<=9;++i) local.push_back(RoutePreset::capture(prefix+" ("+std::to_string(i)+")",{},2));
    const auto file = lib.dir / "Keys.fbroutes";
    exportPresets(file,{RoutePreset::capture(prefix+"live",{},3)});
    auto plan = previewPresets(file,local);
    REQUIRE(plan.additions.size() == 1);
    CHECK(plan.additions.front().name == prefix.substr(0,19*4)+" (10)");
    savePresets(lib.file,{},plan.additions);
    CHECK(loadPresets(lib.file) == plan.additions);
}

TEST_CASE("Portable routing checks capacity after skipping duplicates and never imports a prefix") {
    Library lib;
    const auto file = lib.dir / "Full.fbroutes";
    Presets full;
    for (size_t i=0;i<presetLimit;++i) full.push_back(RoutePreset::capture(std::to_string(i),{},7));
    exportPresets(file,full);
    CHECK(previewPresets(file,full).skipped == int(presetLimit));
    CHECK(previewPresets(file,{}).additions == full);
    full.back().tracks = 4;
    savePresets(lib.file,{},full);
    auto plan = previewPresets(file,full);
    CHECK(plan.included.none());
    CHECK(plan.skipped == 31);
    CHECK_THROWS(plan.mergedWith(full));
    plan.selectAll(true);
    CHECK_THROWS(plan.mergedWith(full));
    CHECK(loadPresets(lib.file) == full);
    CHECK_FALSE(fs::exists(lib.backup));
    full.pop_back();
    CHECK(previewPresets(file,full).additions.size() == 1);
}

TEST_CASE("Selective routing imports keep file order, alias names and the reviewed snapshot") {
    Library lib;
    const auto file = lib.dir / "Selection.fbroutes";
    const Presets local{RoutePreset::capture("Club",{},1)};
    const Presets source{RoutePreset::capture("Club",{},2),RoutePreset::capture("Spare",{},1),
                           RoutePreset::capture("Club (2)",{},3),RoutePreset::capture("Solo",{},4)};
    exportPresets(file,source);
    savePresets(lib.file,{},local);
    auto plan = previewPresets(file,local);
    CHECK(plan.included.count() == 4);
    plan.selectAll(false);
    CHECK_THROWS(plan.mergedWith(local));
    plan.included.set(3).set(0);
    fs::remove(file);
    const auto next = plan.mergedWith(local);
    REQUIRE(next.size() == 3);
    CHECK(next.front() == local.front());
    CHECK(next[1].name == "Club (3)");
    CHECK(next[1].tracks == 2);
    CHECK(next.back() == source.back());
    CHECK(loadPresets(lib.file) == local);
    savePresets(lib.file,local,next);
    CHECK(loadPresets(lib.backup) == local);
    CHECK(loadPresets(lib.file) == next);
    exportPresets(file,source);
    const auto again = previewPresets(file,next);
    CHECK(again.skipped == 2);
    CHECK(again.included.count() == 2);
    CHECK(again.additions == Presets{source[1],source[2]});
}

TEST_CASE("Selective routing can fill the last two slots from a 32-row preview") {
    Library lib;
    const auto file = lib.dir / "Tour.fbroutes";
    Presets local, incoming;
    for (size_t i = 0; i < presetLimit; ++i) {
        incoming.push_back(RoutePreset::capture("Tour "+std::to_string(i),{},unsigned(i)));
        if (i < presetLimit-2) local.push_back(RoutePreset::capture(std::to_string(i),{},7));
    }
    exportPresets(file,incoming);
    auto plan = previewPresets(file,local);
    REQUIRE(plan.additions.size() == 32);
    CHECK(plan.included.none());
    plan.selectAll(true);
    CHECK(plan.included.count() == 32);
    CHECK_THROWS(plan.mergedWith(local));
    plan.selectAll(false);
    plan.included.set(31).set(0);
    auto merged = plan.mergedWith(local);
    REQUIRE(merged.size() == 32);
    CHECK(merged[30] == incoming.front());
    CHECK(merged[31] == incoming.back());
    plan.included.set(5);
    CHECK_THROWS(plan.mergedWith(local));
}

TEST_CASE("Selective routing refuses invalid selection bits and stale destination writes") {
    Library lib;
    const auto file = lib.dir / "Single.fbroutes";
    const Presets incoming{RoutePreset::capture("New",{},15)};
    exportPresets(file,incoming);
    auto plan = previewPresets(file,{});
    plan.included.set(31);
    CHECK_THROWS(plan.mergedWith({}));
    plan.selectAll(true);
    const Presets other{RoutePreset::capture("Other",{},8)};
    savePresets(lib.file,{},other);
    CHECK_THROWS(savePresets(lib.file,{},plan.mergedWith({})));
    CHECK(loadPresets(lib.file) == other);
    CHECK_FALSE(fs::exists(lib.backup));
}

TEST_CASE("Portable routing export requires confirmation and leaves unreadable files alone") {
    Library lib;
    const Presets one{RoutePreset::capture("Single",{},0)};
    const Presets two{one[0],RoutePreset::capture("Pair",{},15)};
    CHECK_THROWS(exportPresets(lib.file,one));
    lib.file = lib.dir / "Copy.fbroutes";
    lib.backup = lib.dir / "Copy.fbroutes.bak";
    CHECK_THROWS(exportPresets(lib.file,{}));
    CHECK_FALSE(fs::exists(lib.file));
    exportPresets(lib.file,one);
    CHECK_THROWS(exportPresets(lib.file,two));
    CHECK(loadPresets(lib.file) == one);
    exportPresets(lib.file,two,&one);
    CHECK(loadPresets(lib.backup) == one);
    CHECK(loadPresets(lib.file) == two);
    CHECK_THROWS(exportPresets(lib.file,one,&one));
    CHECK(loadPresets(lib.file) == two);
    lib.write("bad");
    CHECK_THROWS(exportPresets(lib.file,one,&one));
    CHECK(fs::file_size(lib.file) == 3);
    CHECK(loadPresets(lib.backup) == one);
}

TEST_CASE("Portable routing rejects missing, empty, malformed and misleading files") {
    Library lib;
    CHECK_THROWS(previewPresets(lib.file,{}));
    lib.write(R"({"version":1,"presets":[]})");
    CHECK_THROWS(previewPresets(lib.file,{}));
    for (auto name : {"A\\u0085B","\\u00a0B","A\\u3000","A\\u202eB","A\\u200bB","A\\u2067B","A\\u200e","\\u200fB","A\\u2060B","A\\u061c"}) {
        lib.write(std::string(R"({"version":1,"presets":[{"name":")")+name+
                  R"(","channels":[1,2,10,11],"tracks":15,"offsetMs":0}]})");
        REQUIRE(loadPresets(lib.file).size() == 1);
        CHECK_THROWS(previewPresets(lib.file,{}));
    }
    lib.write(R"({"version":1,"presets":[{"name":"Rig","channels":[1,2,10,11],"tracks":15,"offsetMs":0,"port":"a"}]})");
    CHECK_THROWS(previewPresets(lib.file,{}));
    CHECK_FALSE(fs::exists(lib.backup));
}

TEST_CASE("Portable routing requires safe new names without locking out older libraries") {
    Library lib;
    lib.write(R"({"version":1,"presets":[{"name":"Old\u200e","channels":[1,2,10,11],"tracks":15,"offsetMs":0}]})");
    const auto old = loadPresets(lib.file);
    auto next = old;
    next.push_back(RoutePreset::capture("New",{},7));
    savePresets(lib.file,old,next);
    CHECK(loadPresets(lib.file) == next);
    auto bad = next;
    bad[1].name = "Bad\xe2\x80\x8e";
    CHECK_THROWS(savePresets(lib.file,next,bad));
    CHECK(loadPresets(lib.file) == next);
    CHECK(loadPresets(lib.backup) == old);
    next[0].name = "Fixed";
    savePresets(lib.file,loadPresets(lib.file),next);
    const auto file = lib.dir / "Fixed.fbroutes";
    exportPresets(file,next);
    CHECK(previewPresets(file,{}).additions == next);
}
