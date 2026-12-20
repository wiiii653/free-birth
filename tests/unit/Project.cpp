#include "export/Wave.h"
#include "midi/SequenceFile.h"
#include "project/AtomicFile.h"
#include "sequencer/PatternEditor.h"
#include <doctest/doctest.h>
#include <bit>
#include <fstream>
#include <memory>
#include <nlohmann/json.hpp>
#include <random>
#include <set>

using namespace fb;
namespace fs = std::filesystem;
namespace {
struct Folder {
    fs::path dir = fs::temp_directory_path() / ("natterjack-" + std::to_string(std::random_device{}()));
    Folder() { REQUIRE(fs::create_directory(dir)); }
    ~Folder() { std::error_code ec; fs::remove_all(dir, ec); }
};

std::string bytes(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

uint32_t little(const std::string& data, size_t offset, int width = 4) {
    uint32_t v = 0;
    for (int i = 0; i < width; ++i)
        v |= uint32_t(uint8_t(data.at(offset + i))) << (8 * i);
    return v;
}

int schemaVersion(const std::string& data) {
    const std::string key = "\"schemaVersion\":";
    const auto at = data.find(key);
    REQUIRE(at != std::string::npos);
    int value = 0;
    for (auto i = at + key.size(); i < data.size() && data[i] >= '0' && data[i] <= '9'; ++i)
        value = value * 10 + (data[i] - '0');
    return value;
}

void replaceOnce(std::string& text, const std::string& from, const std::string& to) {
    const auto at = text.find(from);
    REQUIRE(at != std::string::npos);
    text.replace(at, from.size(), to);
}

std::string replaced(std::string text, const std::string& from, const std::string& to) {
    replaceOnce(text, from, to);
    return text;
}

std::string normalisedAppVersion(std::string text) {
    const std::string key = "\"appVersion\":\"";
    const auto at = text.find(key);
    REQUIRE(at != std::string::npos);
    const auto begin = at + key.size();
    const auto end = text.find('"', begin);
    REQUIRE(end != std::string::npos);
    text.replace(begin, end - begin, "0.0.0");
    return text;
}

fs::path fixturePath(const char* name) {
    return fs::path(NATTERJACK_FIXTURE_DIR) / name;
}

Project defaultProject() {
    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    auto p = Project::capture(engine);
    for (auto& t : p.tracks) {
        t.selected = 0;
        t.voicing = 0;
        t.resolution = 0;
        for (auto& bank : t.banks) {
            bank.length = 16;
            for (auto& lane : bank.lanes) lane = {};
        }
    }
    p.song = Song{};
    p.mapping = midi::Mapping{};
    return p;
}

void expandSynth(Project& p, int track, int mode) {
    p.tracks[track].voicing = mode;
    for (auto& bank : p.tracks[track].banks) {
        bank.lanes.resize(Poly::count);
        for (auto& lane : bank.lanes) lane = {};
    }
}

void assignSample(Project& p) {
    auto& s = p.samples[0][0];
    s.id = 7;
    s.name = "Kick.wav";
    s.start = 0;
    s.end = 10000;
    s.attack = 1;
    s.fade = 5;
    s.gain = 0;
    s.normalize = false;
}

std::string nullFirstBank(std::string text) {
    const std::string marker = "\"banks\":[";
    auto start = text.find(marker);
    REQUIRE(start != std::string::npos);
    start += marker.size();
    const auto next = text.find(",{\"lanes\"", start);
    REQUIRE(next != std::string::npos);
    text.replace(start, next - start, "null");
    return text;
}
}

TEST_CASE("create, save, close, reopen, play and export the same stereo mix") {
    Folder folder;
    auto file = folder.dir / "new beat.fbproj";
    Project saved;
    {
        auto eStorage = std::make_unique<Engine>();
        Engine& e = *eStorage;
        preset(e, 0, 3);
        preset(e, 3, 3);
        e.selectSlot(0, 2);
        e.tracks[0].setLength(64);
        e.bass[0].pattern.set(0, {55, 119, 65, true, true, true});
        e.bass[0].pattern.set(63, {63, 81, 50, true});
        e.tracks[0].pan.store(-100);
        e.tracks[0].gain.store(3);
        e.tracks[2].muted.store(1);
        e.tracks[3].solo.store(1);
        e.tracks[0].solo.store(1);
        e.tracks[3].pan.store(100);
        e.setTempo(137);
        e.setGain(-17);
        e.monitor(true);
        e.play();
        saved = Project::capture(e);
        saved.save(file);
    }
    auto loaded = Project::load(file);
    REQUIRE(saved == loaded);
    auto liveStorage = std::make_unique<Engine>();
    Engine& live = *liveStorage;
    loaded.apply(live);
    CHECK_FALSE(live.playing());
    CHECK(Project::capture(live) == saved);
    live.prepare(48000);
    live.play();
    float left[1024], right[1024];
    float* planes[]{left, right};
    live.render(planes, 2, 1024);
    CHECK(live.takePeak() > 0.001f);
    CHECK(live.tracks[0].peak.load() > 0);
    CHECK(live.tracks[1].peak.load() == 0);
    CHECK(live.tracks[2].peak.load() == 0);
    auto wav = folder.dir / "mix.wav";
    Wave render{48000, 32, 1};
    REQUIRE(render.render(loaded, wav));
    const auto audio = bytes(wav);
    REQUIRE(audio.size() == 58 + 8 * ((48000 * 240 + 136) / 137));
    for (int i = 0; i < 1024; ++i) {
        CHECK(std::bit_cast<float>(little(audio, 58 + i * 8)) == left[i]);
        CHECK(std::bit_cast<float>(little(audio, 62 + i * 8)) == right[i]);
    }
    CHECK(std::all_of(right, right + 1024, [](float x) { return x == 0; }));
    CHECK(little(audio, audio.size() - 8) == 0);
    CHECK(little(audio, audio.size() - 4) == 0);
    live.setGain(-60);
    live.stop();
    REQUIRE(render.render(loaded, wav));
    CHECK(bytes(wav) == audio);
}

TEST_CASE("all WAV rates and resolutions have exact frame count, stereo layout and bounded PCM") {
    Folder folder;
    auto file = folder.dir / "mix.wav";
    auto eStorage = std::make_unique<Engine>();
    Engine& e = *eStorage;
    e.tracks[0].solo.store(1);
    e.tracks[0].pan.store(100);
    e.setTempo(300);
    auto project = Project::capture(e);
    for (int hz : {44100, 48000, 96000}) {
        for (int bits : {16, 24, 32}) {
            Wave format{hz, bits, 1};
            REQUIRE(format.render(project, file));
            auto data = bytes(file);
            const int start = bits == 32 ? 58 : 44;
            const auto payload = size_t(hz * 4 / 5 * bits / 4);
            REQUIRE(data.size() == payload + start);
            CHECK(data.substr(0, 4) == "RIFF");
            CHECK(little(data, 4) == data.size() - 8);
            CHECK(data.substr(8, 8) == "WAVEfmt ");
            CHECK(little(data, 20, 2) == (bits == 32 ? 3 : 1));
            CHECK(little(data, 22, 2) == 2);
            CHECK(little(data, 24) == uint32_t(hz));
            CHECK(little(data, 34, 2) == uint32_t(bits));
            CHECK(little(data, start - 4) == payload);
            uint32_t left = 0, right = 0;
            for (size_t s = start; s < data.size(); s += bits / 4) {
                left |= little(data, s, bits / 8);
                right |= little(data, s + bits / 8, bits / 8);
            }
            CHECK(left == 0);
            CHECK(right != 0);
        }
    }
    auto good = bytes(file);
    std::atomic<bool> cancel{true};
    CHECK_FALSE(Wave{}.render(project, file, &cancel));
    CHECK(bytes(file) == good);
    const Wave bad{12345, 32, 1};
    CHECK_THROWS(bad.render(project, file));
    CHECK(bytes(file) == good);
}

TEST_CASE("invalid data is rejected before the session changes") {
    Folder folder;
    auto file = folder.dir / "input.fbproj";
    auto eStorage = std::make_unique<Engine>();
    Engine& e = *eStorage;
    auto state = Project::capture(e);
    state.save(file);
    const auto original = bytes(file);
    auto reject = [&](std::string from, std::string to) {
        auto text = original;
        auto at = text.find(from);
        REQUIRE(at != std::string::npos);
        text.replace(at, from.size(), to);
        std::ofstream(file, std::ios::binary) << text;
        CHECK_THROWS(Project::load(file).apply(e));
        CHECK(Project::capture(e) == state);
    };
    reject("\"schemaVersion\":5", "\"schemaVersion\":6");
    reject("\"bus\":[9", "\"bus\":[31");
    reject("\"voices\":[[0,0,8,50", "\"voices\":[[0,0,8,14");
    reject("\"voices\":[[0,0,8,50", "\"voices\":[[0,0,8,50,50");
    reject("\"resolution\":0", "\"resolution\":4");
    reject("\"steps\":0", "\"steps\":129");
    reject("-1,-1,0,false]", "-1,-1,13,false]");
    reject("\"clips\":[0", "\"clips\":[5");
    reject("\"bars\":1", "\"bars\":0");
    reject("\"midiCC\":[-1,-1", "\"midiCC\":[1,1");
    reject("\"midiCC\":[-1", "\"midiCC\":[2048");
    reject("\"swing\":50", "\"swing\":76");
    reject("\"seed\":338", "\"seed\":0");
    reject("\"division\":3", "\"division\":5");
    reject("\"automation\":[[-99", "\"automation\":[[-1");
    reject("\"values\":[0,0,0", "\"values\":[0,-13,0");
    reject(",100,1,-1,-1,0,false]", ",101,1,-1,-1,0,false]");
    reject(",100,1,-1,-1,0,false]", ",100,5,-1,-1,0,false]");
    reject(",100,1,-1,-1,0,false]", ",100,1,-2,-1,0,false]");
    reject("\"bpm\":120", "\"bpm\":120.5");
    reject("\"pan\":0", "\"pan\":18446744073709551615");
    reject("\"selected\":0", "\"selected\":4");
    reject("\"length\":16", "\"length\":65");
    reject("\"mute\":false", "\"mute\":1");
    reject("\"assetReferences\":[]", "\"assetReferences\":[\"../asset\"]");
    reject("[36,116,68,true", "[36,0,68,true");
    reject("[380,72", "[380,101");
    reject("\"kits\":[", "\"kits\":[[],");
    reject("{", "{\"appVersion\":\"0.0.0\",");
    std::ofstream(file, std::ios::binary) << original << char(0) << "junk";
    CHECK_THROWS(Project::load(file));
    reject("{", std::string(32, '['));
    std::ofstream(file) << original.substr(0, 1000);
    CHECK_THROWS(Project::load(file));
    std::ofstream(file) << std::string(1048577, ' ');
    CHECK_THROWS(Project::load(file));
}

TEST_CASE("backup and abandoned writes preserve the last committed version") {
    Folder folder;
    auto file = folder.dir / "beat.fbproj";
    auto backup = folder.dir / "beat.fbproj.bak";
    auto eStorage = std::make_unique<Engine>();
    Engine& e = *eStorage;
    auto first = Project::capture(e);
    first.save(file);
    {
        AtomicFile abandoned(file);
        abandoned.write("interrupted", 11);
        CHECK(Project::load(file) == first);
    }
    auto invalid = first;
    invalid.tracks[0].pan = -101;
    CHECK_THROWS(invalid.save(file));
    invalid = first;
    invalid.tracks[0].banks[3].length = 65;
    CHECK_THROWS(invalid.apply(e));
    invalid = first;
    invalid.tracks[1].selected = -1;
    CHECK_THROWS(invalid.apply(e));
    CHECK(first == Project::capture(e));
    CHECK(Project::load(file) == first);
    auto next = first;
    next.tempo = 100;
    next.save(file);
    CHECK(Project::load(file) == next);
    CHECK(Project::load(backup) == first);
    fs::remove(backup);
    fs::create_directory(backup);
    CHECK_THROWS(first.save(file));
    CHECK(Project::load(file) == next);
    CHECK(std::distance(fs::directory_iterator(folder.dir), fs::directory_iterator{}) == 2);
}

TEST_CASE("legacy .rbnext and .rbnext.bak projects load without changing their bytes") {
    Folder folder;
    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    auto state = Project::capture(engine);
    state.tempo = 137;
    auto current = folder.dir / "current.fbproj";
    state.save(current);
    const auto original = bytes(current);
    auto legacy = folder.dir / "old song.rbnext";
    auto backup = folder.dir / "old song.rbnext.bak";
    std::ofstream(legacy, std::ios::binary) << original;
    std::ofstream(backup, std::ios::binary) << original;
    CHECK(Project::load(legacy) == state);
    CHECK(Project::load(backup) == state);
    CHECK(bytes(legacy) == original);
    CHECK(bytes(backup) == original);
}

TEST_CASE("plain save on a legacy .rbnext targets its sibling .fbproj and refuses an existing one") {
    Folder folder;
    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    auto state = Project::capture(engine);
    auto legacy = folder.dir / "old song.rbnext";
    state.save(legacy);
    const auto legacyBytes = bytes(legacy);
    const auto target = projectSavePath(legacy);
    CHECK(target == folder.dir / "old song.fbproj");
    CHECK_FALSE(fs::exists(target));
    CHECK(projectSavePath(target) == target);
    auto updated = state;
    updated.tempo = 111;
    updated.save(target);
    CHECK(Project::load(target) == updated);
    CHECK(bytes(legacy) == legacyBytes);
    Folder conflict;
    auto old = conflict.dir / "same.rbnext";
    state.save(old);
    auto existing = conflict.dir / "same.fbproj";
    auto other = state;
    other.tempo = 99;
    other.save(existing);
    const auto oldBytes = bytes(old);
    const auto existingBytes = bytes(existing);
    bool refused = false;
    try {
        (void)projectSavePath(old);
    } catch (const std::runtime_error& e) {
        refused = true;
        CHECK(std::string(e.what()).find("Save as") != std::string::npos);
    }
    CHECK(refused);
    CHECK(bytes(old) == oldBytes);
    CHECK(bytes(existing) == existingBytes);
}

TEST_CASE("recovery checkpoints prefer .fbproj and fall back to legacy .rbnext files") {
    Folder folder;
    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    auto older = Project::capture(engine);
    older.tempo = 101;
    auto olderBackup = older;
    olderBackup.tempo = 102;
    auto newer = older;
    newer.tempo = 103;
    auto legacy = folder.dir / "Recovery.rbnext";
    auto legacyBackup = folder.dir / "Recovery.rbnext.bak";
    auto current = folder.dir / "Recovery.fbproj";
    auto currentBackup = folder.dir / "Recovery.fbproj.bak";
    older.save(legacy);
    olderBackup.save(legacyBackup);
    CHECK(loadRecovery(folder.dir) == older);
    newer.save(current);
    CHECK(loadRecovery(folder.dir) == newer);
    newer.save(currentBackup);
    std::ofstream(current, std::ios::binary) << "corrupt";
    CHECK(loadRecovery(folder.dir) == newer);
    CHECK(recoveryCandidates(folder.dir) ==
          std::vector<fs::path>{current, currentBackup, legacy, legacyBackup});
    std::ofstream(currentBackup, std::ios::binary) << "corrupt";
    CHECK(loadRecovery(folder.dir) == older);
    clearRecovery(folder.dir);
    CHECK(recoveryCandidates(folder.dir).empty());
    Folder empty;
    CHECK_FALSE(loadRecovery(empty.dir));
}

TEST_CASE("MIDI track names use Drum 08 and Drum 09") {
    Folder folder;
    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    const auto file = folder.dir / "names.mid";
    midi::exportSequence(file, Project::capture(engine), 1);
    const auto data = bytes(file);
    for (const auto* name : {"Acid A", "Acid B", "Drum 08", "Drum 09"}) {
        const std::string marker = std::string("\0\xff\x03", 3) + char(std::string(name).size()) + name;
        CHECK(data.find(marker) != std::string::npos);
    }
}

TEST_CASE("slot switches latch at the next edge and preserve independent lengths and histories") {
    auto eStorage = std::make_unique<Engine>();
    Engine& e = *eStorage;
    auto& t = e.tracks[0];
    PatternEditor edit(e.bass[0].pattern);
    const auto copy = edit.copy();
    e.prepare(48000);
    e.play();
    e.render(nullptr, 0, 6001);
    CHECK(t.position.load() == 1);
    e.selectSlot(0, 1);
    edit.paste(copy);
    t.setLength(64);
    edit.edit(63, {77, 100, 60, true});
    e.render(nullptr, 0, 5999);
    CHECK(t.position.load() == 1);
    e.render(nullptr, 0, 1);
    CHECK(t.position.load() == 0);
    CHECK(e.tracks[1].position.load() == 2);
    e.render(nullptr, 0, 63 * 6000);
    CHECK(t.position.load() == 63);
    e.render(nullptr, 0, 6000);
    CHECK(t.position.load() == 0);
    e.selectSlot(0, 0);
    CHECK(t.steps() == 16);
    CHECK_FALSE(edit.canUndo());
    e.selectSlot(0, 1);
    CHECK(t.steps() == 64);
    CHECK(edit.copy()[63].note == 77);
    edit.undo();
    CHECK(edit.copy() == copy);
    edit.undo();
    CHECK(edit.copy() == Pattern::Steps{});
    e.selectSlot(2, 3);
    e.kits[0].reset();
    e.kits[0].trigger(0, 3);
    CHECK_FALSE(e.kits[0].active(drums::kick));
}

TEST_CASE("mute wins over solo, hard pan settles, and a mono device folds down both sides") {
    auto firstStorage = std::make_unique<Engine>(), secondStorage = std::make_unique<Engine>();
    Engine& e = *firstStorage;
    Engine& mono = *secondStorage;
    for (auto* engine : {&e, &mono}) {
        engine->tracks[0].solo.store(1);
        engine->tracks[0].pan.store(-100);
        engine->tracks[0].gain.store(6);
        engine->setGain(-12);
        engine->prepare(44100);
        engine->play();
    }
    float left[1024], right[1024], centre[1024];
    float* stereo[]{left, right};
    float* single[]{centre};
    e.render(stereo, 2, 1024);
    mono.render(single, 1, 1024);
    CHECK(e.takePeak() > 0.01f);
    CHECK(e.tracks[0].peak.exchange(0) > 0);
    for (int i = 0; i < 1024; ++i) {
        REQUIRE(std::abs(left[i]) <= 0.252f);
        REQUIRE(right[i] == 0);
        REQUIRE(centre[i] == left[i] * 0.5f);
    }
    e.tracks[0].pan.store(100);
    e.render(stereo, 2, 1024);
    CHECK(std::all_of(left + 500, left + 1024, [](float x) { return x == 0; }));
    CHECK(std::any_of(right + 500, right + 1024, [](float x) { return x != 0; }));
    e.tracks[0].muted.store(1);
    e.render(stereo, 2, 1024);
    CHECK(std::all_of(right + 500, right + 1024, [](float x) { return x == 0; }));
    e.render(nullptr, 0, 5000);
    CHECK(e.tracks[0].position.load() == 1);
}

TEST_CASE("schema 1 projects upgrade with a dry mix and unmodified timing") {
    Folder folder;
    auto file = folder.dir / "legacy.fbproj";
    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    auto state = Project::capture(engine);
    state.save(file);
    auto text = bytes(file);
    auto replace = [&](std::string key, std::string replacement) {
        const auto start = text.find(key);
        REQUIRE(start != std::string::npos);
        text.replace(start, key.size(), replacement);
    };
    replace("\"schemaVersion\":5", "\"schemaVersion\":1");
    replace("\"appVersion\":\"" NATTERJACK_VERSION "\"", "\"appVersion\":\"0.3.0\"");
    replace(",\"seed\":338,\"swing\":50", "");
    const auto start = text.find("\"automation\":");
    const auto end = text.find("\"instruments\":");
    REQUIRE(start < end);
    text.replace(start, end - start, "\"automation\":[],\"effects\":[],");
    size_t index = 0;
    const std::string fields = ",100,1,-1,-1,0,false]";
    while ((index = text.find(fields, index)) != std::string::npos)
        text.erase(index, fields.size() - 1);
    std::ofstream(file, std::ios::binary) << text;
    auto loaded = Project::load(file);
    CHECK(loaded == state);
    loaded.save(file);
    CHECK(Project::load(file) == state);
    CHECK(bytes(folder.dir / "legacy.fbproj.bak") == text);
}

TEST_CASE("project automation and fixed seeds yield repeatable wet WAVs after reopen") {
    Folder folder;
    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    auto state = Project::capture(engine);
    state.swing = 66;
    state.tempo = 190;
    state.seed = 481;
    for (auto& s : state.tracks[0].banks[0].lanes[0]) {
        s.probability = 52;
        s.ratchets = 3;
        s.lockA = 42;
        s.lockB = 99;
    }
    state.effects.division = 2;
    state.effects.values[fx::delay] = 45;
    state.effects.values[fx::reverb] = 33;
    state.effects.lanes[fx::mid][5] = -9;
    state.effects.lanes[fx::drive][7] = 98;
    const auto file = folder.dir / "wet.fbproj";
    state.save(file);
    const auto loaded = Project::load(file);
    REQUIRE(loaded == state);
    loaded.apply(engine);
    REQUIRE(Project::capture(engine) == loaded);
    Wave options{44100, 24, 1};
    const auto wav = folder.dir / "render.wav";
    REQUIRE(options.render(state, wav));
    const auto first = bytes(wav);
    REQUIRE(options.render(loaded, wav));
    CHECK(bytes(wav) == first);
    state.effects.bypass = true;
    REQUIRE(options.render(state, wav));
    CHECK(bytes(wav) != first);
    state.effects.bypass = false;
    state.seed = 482;
    REQUIRE(options.render(state, wav));
    CHECK(bytes(wav) != first);
}

TEST_CASE("song and mappings round trip and four headroom-preserving stems are complete or absent") {
    Folder folder;
    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    auto p = Project::capture(engine);
    p.song.enabled = true;
    p.song.length = 2;
    p.song.scenes[1].clips = {Scene::rest, 1, 3, 2};
    p.mapping.bind(4, 2022);
    p.tempo = 240;
    p.tracks[0].pan = -100;
    p.tracks[3].mute = true;
    p.effects.values[fx::drive] = 100;
    const auto file = folder.dir / "song.fbproj";
    p.save(file);
    const auto loaded = Project::load(file);
    REQUIRE(loaded == p);
    loaded.apply(engine);
    CHECK(Project::capture(engine) == p);
    const Wave render{44100, 16, 8};
    auto stems = folder.dir / "demo.stems";
    std::atomic<bool> cancel{true};
    CHECK_FALSE(render.stems(p, stems, &cancel));
    CHECK_FALSE(fs::exists(stems));
    cancel.store(false);
    std::atomic<int> progress{0};
    REQUIRE(render.stems(loaded, stems, &cancel, &progress));
    CHECK(progress.load() == 100);
    CHECK_THROWS(render.stems(p, stems));
    auto master = folder.dir / "mix.wav";
    REQUIRE(render.render(loaded, master));
    CHECK(fs::file_size(master) == 44 + 88200 * 4);
    int count = 0;
    std::set<std::string> stemNames;
    for (const auto& entry : fs::directory_iterator(stems)) {
        const auto data = bytes(entry.path());
        REQUIRE(data.size() == 58 + 88200 * 8);
        CHECK(little(data, 20, 2) == 3);
        CHECK(little(data, 46) == 88200);
        for (auto offset : {size_t(58), size_t(62), data.size() - 8, data.size() - 4})
            CHECK(std::bit_cast<float>(little(data, offset)) == 0.f);
        const auto name = entry.path().filename().string();
        stemNames.insert(name);
        float left = 0, right = 0;
        for (size_t i = 58; i < data.size(); i += 8) {
            left = std::max(left, std::abs(std::bit_cast<float>(little(data, i))));
            right = std::max(right, std::abs(std::bit_cast<float>(little(data, i + 4))));
        }
        if (name == "04-Drum-09.wav") CHECK(left + right == 0);
        else CHECK(left > 0);
        if (name == "01-Acid-A.wav") CHECK(right == 0);
        ++count;
    }
    CHECK(count == 4);
    CHECK(stemNames == std::set<std::string>{"01-Acid-A.wav", "02-Acid-B.wav", "03-Drum-08.wav", "04-Drum-09.wav"});
    p.master = -55;
    p.effects.values[fx::drive] = 0;
    p.mute = true;
    REQUIRE(render.stems(p, folder.dir / "dry"));
    CHECK(bytes(stems / "01-Acid-A.wav") == bytes(folder.dir / "dry/01-Acid-A.wav"));
}

TEST_CASE("schema 2 migrates with no song or mapped MIDI controls") {
    Folder folder;
    auto file = folder.dir / "m4.fbproj";
    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    auto state = Project::capture(engine);
    state.save(file);
    auto text = bytes(file);
    text.replace(text.find("\"schemaVersion\":5"), 17, "\"schemaVersion\":2");
    auto remove = [&](std::string key, std::string next) {
        auto begin = text.find(key);
        auto end = text.find(next);
        REQUIRE(begin < end);
        text.erase(begin, end - begin);
    };
    const std::string extra = ",0,false]";
    for (size_t at = 0; (at = text.find(extra, at)) != std::string::npos;)
        if (text.substr(at-5, 5) == "-1,-1") text.erase(at, extra.size()-1);
        else ++at;
    remove("\"midiCC\":", "\"mixer\":");
    remove("\"song\":", "\"transport\":");
    std::ofstream(file, std::ios::binary) << text;
    CHECK(Project::load(file) == state);
}

TEST_CASE("recorded scenes preserve nudges, protection and partial swung bars through disk and export") {
    Folder folder;
    auto eStorage = std::make_unique<Engine>();
    Engine& e = *eStorage;
    e.prepare(48000);
    e.swing.store(65);
    e.tracks[0].resolution.store(3);
    auto note = e.bass[0].pattern.get(0);
    note.shift = 9;
    note.protect = true;
    e.bass[0].pattern.set(0, note);
    REQUIRE(e.record());
    e.render(nullptr, 0, 500);
    e.selectSlot(2, 1, 4);
    e.render(nullptr, 0, 24000);
    e.stop();
    e.timeline.apply(e.take.read());
    const auto state = Project::capture(e);
    REQUIRE(state.song.steps() == 5);
    const auto file = folder.dir / "take.fbproj";
    state.save(file);
    const auto loaded = Project::load(file);
    CHECK(loaded == state);
    Wave render{48000, 24, 1};
    REQUIRE(render.render(loaded, folder.dir / "first.wav"));
    REQUIRE(render.render(state, folder.dir / "second.wav"));
    const auto result = bytes(folder.dir / "first.wav");
    CHECK(result == bytes(folder.dir / "second.wav"));
    CHECK(result.size() == 44 + 31800 * 6);
    REQUIRE(render.stems(loaded, folder.dir / "stems"));
    CHECK(fs::file_size(folder.dir / "stems/01-Acid-A.wav") == 58 + 31800 * 8);
}

TEST_CASE("schema 4 opens dry and schema 5 retains layers on stems but master effects only on the mix") {
    Folder folder;
    auto file = folder.dir / "sound.fbproj";
    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    auto state = Project::capture(engine);
    state.save(file);
    auto text = bytes(file);
    text.replace(text.find("\"schemaVersion\":5"), 17, "\"schemaVersion\":4");
    auto begin = text.find(",\"sound\":");
    auto end = text.find(",\"transport\":");
    REQUIRE(begin < end);
    text.erase(begin, end - begin);
    std::ofstream(file, std::ios::binary) << text;
    auto legacy = Project::load(file);
    CHECK(legacy == state);
    Wave render{48000, 24, 1};
    REQUIRE(render.render(legacy, folder.dir / "old.wav"));
    REQUIRE(render.render(state, folder.dir / "clean.wav"));
    CHECK(bytes(folder.dir / "old.wav") == bytes(folder.dir / "clean.wav"));
    preset(engine, 0, 5);
    auto layered = Project::capture(engine);
    auto wet = layered;
    wet.effects.sound = {12, 68, 34, 7, 42, 66, -22, 8, 8, 135, 3, 70, 2};
    wet.save(file);
    auto loaded = Project::load(file);
    CHECK(loaded == wet);
    REQUIRE(render.render(loaded, folder.dir / "wet.wav"));
    REQUIRE(render.render(layered, folder.dir / "layers.wav"));
    CHECK(bytes(folder.dir / "wet.wav") != bytes(folder.dir / "layers.wav"));
    CHECK(bytes(folder.dir / "clean.wav") != bytes(folder.dir / "layers.wav"));
    REQUIRE(render.stems(loaded, folder.dir / "wet"));
    REQUIRE(render.stems(layered, folder.dir / "layers"));
    CHECK(bytes(folder.dir / "wet/01-Acid-A.wav") == bytes(folder.dir / "layers/01-Acid-A.wav"));
}

TEST_CASE("schema 8 round trips all pattern pages, synth voicings, samples, rests and selection") {
    Folder folder;
    auto file = folder.dir / "pages.fbproj";
    auto p = defaultProject();
    expandSynth(p, 0, Poly::poly);
    expandSynth(p, 1, Poly::solo);
    assignSample(p);
    for (int t = 0; t < 4; ++t) {
        for (int page = 0; page < Pattern::pages; ++page) {
            const int slot = page * Pattern::pageSize + t % Pattern::pageSize;
            auto& bank = p.tracks[t].banks[slot];
            bank.length = 16 + page;
            bank.lanes[0][page * 3] = {48 + t + page * 4, 90 + page, 60 + page * 5, true, page % 2 == 0};
            bank.lanes[0][page * 3].shift = page - 1;
        }
    }
    p.tracks[0].selected = 15; // D4, page 4.
    p.tracks[1].selected = 4;
    p.song.enabled = true;
    p.song.length = 2;
    p.song.scenes[0] = {{15, Scene::rest, 4, 12}, 2, 23, true};
    p.song.scenes[1].clips = {Scene::rest, 8, 15, 0};
    p.save(file);
    const auto text = bytes(file);
    CHECK(schemaVersion(text) == 8);
    CHECK(text.find("\"clips\":[15,-1,4,12]") != std::string::npos);
    CHECK(text.find("\"banks\":[null,") != std::string::npos);
    const auto loaded = Project::load(file);
    CHECK(loaded == p);
    CHECK(loaded.tracks[0].selected == 15);
    CHECK(loaded.song.scenes[0].clips == std::array<int, 4>{15, Scene::rest, 4, 12});
    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    loaded.apply(engine);
    CHECK(Project::capture(engine) == p);
}

TEST_CASE("schema choice keeps page one on schemas 5 to 7 and uses 8 for each pattern-page reason") {
    Folder folder;
    auto file = folder.dir / "choice.fbproj";
    auto p5 = defaultProject();
    p5.save(file);
    const auto clean5 = bytes(file);
    CHECK(schemaVersion(clean5) == 5);

    auto p6 = p5;
    assignSample(p6);
    p6.save(file);
    CHECK(schemaVersion(bytes(file)) == 6);

    auto p7 = p5;
    expandSynth(p7, 0, Poly::poly);
    p7.save(file);
    CHECK(schemaVersion(bytes(file)) == 7);

    auto changedPattern = p5;
    changedPattern.tracks[2].banks[9].lanes[4][7].enabled = true;
    changedPattern.save(file);
    CHECK(schemaVersion(bytes(file)) == 8);
    auto clearedPattern = changedPattern;
    clearedPattern.tracks[2].banks[9].lanes[4][7] = {};
    clearedPattern.save(file);
    CHECK(schemaVersion(bytes(file)) == 5);

    auto changedSelected = p5;
    changedSelected.tracks[1].selected = 4;
    changedSelected.save(file);
    CHECK(schemaVersion(bytes(file)) == 8);
    changedSelected.tracks[1].selected = 0;
    changedSelected.save(file);
    CHECK(schemaVersion(bytes(file)) == 5);

    auto changedClip = p5;
    changedClip.song.scenes[0].clips[3] = 4;
    changedClip.save(file);
    CHECK(schemaVersion(bytes(file)) == 8);
    changedClip.song.scenes[0].clips[3] = 0;
    changedClip.save(file);
    CHECK(schemaVersion(bytes(file)) == 5);

    auto withSamples = changedClip;
    assignSample(withSamples);
    withSamples.song.scenes[0].clips[2] = 15;
    withSamples.save(file);
    CHECK(schemaVersion(bytes(file)) == 8);
    withSamples.song.scenes[0].clips[2] = 0;
    withSamples.save(file);
    CHECK(schemaVersion(bytes(file)) == 6);

    auto withNewLock = p5;
    withNewLock.tracks[0].banks[0].lanes[0][2].lockD = 40;
    withNewLock.save(file);
    CHECK(schemaVersion(bytes(file)) == 8);
    withNewLock.tracks[0].banks[0].lanes[0][2].lockD = -1;
    withNewLock.save(file);
    CHECK(bytes(file) == clean5);

    auto withDrumLock = p5;
    withDrumLock.tracks[2].banks[0].lanes[3][4].lockC = 70;
    withDrumLock.save(file);
    CHECK(schemaVersion(bytes(file)) == 8);
    withDrumLock.tracks[2].banks[0].lanes[3][4].lockC = -1;
    withDrumLock.save(file);
    CHECK(bytes(file) == clean5);

    auto page8 = p5;
    page8.tracks[1].selected = 5;
    page8.save(file);
    const auto clean8 = bytes(file);
    REQUIRE(schemaVersion(clean8) == 8);
    auto withPageLock = page8;
    withPageLock.tracks[1].banks[2].lanes[0][5].lockE = 55;
    withPageLock.save(file);
    CHECK(schemaVersion(bytes(file)) == 8);
    CHECK(bytes(file) != clean8);
    withPageLock.tracks[1].banks[2].lanes[0][5].lockE = -1;
    withPageLock.save(file);
    CHECK(bytes(file) == clean8);
}

TEST_CASE("rest maps to 4 in schemas 3 to 7 and back to rest in both directions") {
    Folder folder;
    auto file = folder.dir / "rests.fbproj";
    auto base = defaultProject();
    base.song.enabled = true;
    base.song.length = 1;
    base.song.scenes[0].clips = {1, Scene::rest, 2, Scene::rest};
    for (int schema : {5, 6, 7}) {
        auto p = base;
        if (schema == 6) assignSample(p);
        if (schema == 7) expandSynth(p, 0, Poly::poly);
        p.save(file);
        auto text = bytes(file);
        CHECK(schemaVersion(text) == schema);
        CHECK(text.find("\"clips\":[1,4,2,4]") != std::string::npos);
        const auto loaded = Project::load(file);
        CHECK(loaded.song.scenes[0].clips == std::array<int, 4>{1, Scene::rest, 2, Scene::rest});
    }
    auto base5 = base;
    base5.save(file);
    const auto schema5 = bytes(file);
    {
        auto text = schema5;
        replaceOnce(text, "\"schemaVersion\":5", "\"schemaVersion\":4");
        std::ofstream(file, std::ios::binary) << text;
        const auto loaded = Project::load(file);
        CHECK(loaded.song.scenes[0].clips == std::array<int, 4>{1, Scene::rest, 2, Scene::rest});
    }
    {
        auto text = schema5;
        replaceOnce(text, "\"schemaVersion\":5", "\"schemaVersion\":3");
        const std::string steps = ",100,1,-1,-1,0,false]";
        for (size_t at = 0; (at = text.find(steps, at)) != std::string::npos;)
            text.replace(at, steps.size(), ",100,1,-1,-1]");
        std::ofstream(file, std::ios::binary) << text;
        const auto loaded = Project::load(file);
        CHECK(loaded.song.scenes[0].clips == std::array<int, 4>{1, Scene::rest, 2, Scene::rest});
    }
}

TEST_CASE("schema 8 round trips songs of 17 and 64 scenes with parked scenes and falls back when default") {
    Folder folder;
    auto file = folder.dir / "long-song.fbproj";
    auto p = defaultProject();
    p.tracks[0].banks[5].lanes[0][0].enabled = true;
    p.tracks[1].banks[10].lanes[0][1].enabled = true;
    p.tracks[2].banks[15].lanes[4][2].enabled = true;
    p.tracks[3].banks[4].lanes[0][3].enabled = true;
    p.song.enabled = true;
    p.song.length = 17;
    for (int i = 0; i < 17; ++i) {
        auto& scene = p.song.scenes[i];
        scene.clips = {i % 16, i % 3 == 0 ? Scene::rest : (i + 4) % 16, 4 + i % 12, (i + 11) % 16};
        scene.bars = 1 + i % 8;
        scene.duration = i % 4 ? (i * 7) % 129 : 0;
        scene.carry = i % 2 == 0;
    }
    p.song.scenes[20] = {{5, Scene::rest, 12, 3}, 3, 33, true};
    p.save(file);
    auto text = bytes(file);
    CHECK(schemaVersion(text) == 8);
    const auto doc = nlohmann::json::parse(text);
    CHECK(doc.at("song").at("length") == 17);
    CHECK(doc.at("song").at("scenes").size() == 21);
    CHECK(Project::load(file) == p);
    CHECK(bytes(file) == text);
    // A shorter song still saves parked scene 20, which survives shortening and lengthening.
    auto parked = p;
    parked.song.length = 5;
    parked.save(file);
    CHECK(schemaVersion(bytes(file)) == 8);
    const auto loadedParked = Project::load(file);
    CHECK(loadedParked == parked);
    CHECK(loadedParked.song.scenes[20].clips == std::array<int, 4>{5, Scene::rest, 12, 3});
    CHECK(loadedParked.song.scenes[20].duration == 33);
    parked.song.length = 20;
    parked.save(file);
    CHECK(Project::load(file).song.scenes[20] == parked.song.scenes[20]);

    auto many = defaultProject();
    many.song.enabled = true;
    many.song.length = Song::capacity;
    for (int i = 0; i < Song::capacity; ++i) {
        auto& scene = many.song.scenes[i];
        scene.clips = {i % 16, (i + 5) % 16, i % 4 == 0 ? Scene::rest : (i + 9) % 16, (i + 13) % 16};
        scene.bars = 1 + i % 8;
        scene.duration = i % 3 ? (i * 5) % 129 : 0;
        scene.carry = i % 2 == 1;
    }
    many.save(file);
    text = bytes(file);
    CHECK(schemaVersion(text) == 8);
    CHECK(nlohmann::json::parse(text).at("song").at("scenes").size() == Song::capacity);
    CHECK(Project::load(file) == many);

    auto base = defaultProject();
    base.song.enabled = true;
    base.song.length = 12;
    for (int i = 0; i < 12; ++i) {
        base.song.scenes[i].clips = {i % 2, i % 3 == 0 ? Scene::rest : 2, 3, 0};
        base.song.scenes[i].bars = 1 + i % 8;
        base.song.scenes[i].duration = i % 2 ? 23 : 0;
        base.song.scenes[i].carry = i % 4 == 0;
    }
    base.save(file);
    const auto lower = bytes(file);
    CHECK(schemaVersion(lower) == 5);
    CHECK(nlohmann::json::parse(lower).at("song").at("scenes").size() == 16);
    CHECK(Project::load(file) == base);
    auto extended = base;
    extended.song.scenes[16].clips[0] = 1;
    extended.save(file);
    CHECK(schemaVersion(bytes(file)) == 8);
    CHECK(nlohmann::json::parse(bytes(file)).at("song").at("scenes").size() == 17);
    CHECK(Project::load(file) == extended);
    extended.song.scenes[16] = Scene{};
    extended.save(file);
    CHECK(bytes(file) == lower);
    base.song.length = 17;
    base.save(file);
    CHECK(schemaVersion(bytes(file)) == 8);
    CHECK(nlohmann::json::parse(bytes(file)).at("song").at("scenes").size() == 17);
    CHECK(Project::load(file) == base);
}

TEST_CASE("schema 8 accepts B1 sixteen-scene files and rejects malformed scene counts and lengths") {
    Folder folder;
    auto file = folder.dir / "bad-songs.fbproj";
    auto b1 = defaultProject();
    b1.tracks[0].selected = 4;
    b1.song.enabled = true;
    b1.song.length = 16;
    b1.save(file);
    auto base = bytes(file);
    REQUIRE(schemaVersion(base) == 8);
    auto doc = nlohmann::json::parse(base);
    REQUIRE(doc.at("song").at("scenes").size() == 16);
    CHECK(Project::load(file) == b1);
    auto reject = [&](const nlohmann::json& bad) {
        std::ofstream(file, std::ios::binary) << bad.dump();
        CHECK_THROWS(Project::load(file));
    };
    auto bad = doc;
    bad["song"]["scenes"].erase(bad["song"]["scenes"].begin() + 15);
    reject(bad);
    bad = doc;
    while (bad["song"]["scenes"].size() < 65) bad["song"]["scenes"].push_back(doc["song"]["scenes"][0]);
    reject(bad);
    bad = doc;
    bad["song"]["length"] = 65;
    reject(bad);
    bad = doc;
    bad["song"]["length"] = 17;
    reject(bad);
    bad = doc;
    bad["song"]["scenes"].push_back(doc["song"]["scenes"][0]);
    bad["song"]["length"] = 18;
    reject(bad);
    for (int schema : {3, 4, 5, 6, 7}) {
        auto legacy = defaultProject();
        if (schema == 6) assignSample(legacy);
        if (schema == 7) expandSynth(legacy, 0, Poly::poly);
        legacy.save(file);
        auto legacyText = bytes(file);
        auto legacySchema = std::to_string(schema);
        if (schema == 3 || schema == 4) {
            replaceOnce(legacyText, "\"schemaVersion\":5", "\"schemaVersion\":" + legacySchema);
        }
        REQUIRE(schemaVersion(legacyText) == schema);
        auto legacyDoc = nlohmann::json::parse(legacyText);
        auto legacyBad = legacyDoc;
        legacyBad["song"]["length"] = 17;
        reject(legacyBad);
        legacyBad = legacyDoc;
        legacyBad["song"]["scenes"].erase(legacyBad["song"]["scenes"].begin() + 15);
        reject(legacyBad);
        legacyBad = legacyDoc;
        legacyBad["song"]["scenes"].push_back(legacyDoc["song"]["scenes"][0]);
        reject(legacyBad);
    }
}

TEST_CASE("malformed schema 8 and null legacy banks are rejected") {
    Folder folder;
    auto file = folder.dir / "bad-pages.fbproj";
    auto p = defaultProject();
    p.tracks[0].selected = 4;
    p.save(file);
    const auto base = bytes(file);
    REQUIRE(schemaVersion(base) == 8);
    auto reject = [&](std::string text) {
        std::ofstream(file, std::ios::binary) << text;
        CHECK_THROWS(Project::load(file));
    };
    reject(replaced(base, "\"banks\":[null,null,null,null,null,null,null,null,null,null,null,null,null,null,null,null]",
                    "\"banks\":[null,null,null,null,null,null,null,null,null,null,null,null,null,null,null]"));
    reject(replaced(base, "\"selected\":4", "\"selected\":16"));
    reject(replaced(base, "\"clips\":[0,0,0,0]", "\"clips\":[16,0,0,0]"));
    reject(replaced(base, "\"clips\":[0,0,0,0]", "\"clips\":[-2,0,0,0]"));
    for (int schema : {5, 6, 7}) {
        auto legacy = defaultProject();
        if (schema == 6) assignSample(legacy);
        if (schema == 7) expandSynth(legacy, 0, Poly::poly);
        legacy.save(file);
        const auto text = bytes(file);
        REQUIRE(schemaVersion(text) == schema);
        reject(nullFirstBank(text));
    }
}

TEST_CASE("schema 8 round trips new locks on all pages, both voicings and drums") {
    Folder folder;
    auto file = folder.dir / "new-locks.fbproj";
    auto p = defaultProject();
    expandSynth(p, 0, Poly::poly);
    expandSynth(p, 1, Poly::solo);
    for (int t = 0; t < 4; ++t) {
        for (int page = 0; page < Pattern::pages; ++page) {
            const int slot = page * Pattern::pageSize + t % Pattern::pageSize;
            auto& bank = p.tracks[t].banks[slot];
            bank.length = 16 + page;
            for (int r = 0; r < int(bank.lanes.size()); ++r) {
                auto& step = bank.lanes[r][page * 3 + r];
                step.enabled = true;
                if (t < 2) {
                    step.lockA = 10 + page + r;
                    step.lockB = 20 + page;
                    step.lockC = 30 + page + r;
                    step.lockD = 40 + page + r;
                    step.lockE = 50 + page + r;
                } else {
                    step.lockA = 15 + page;
                    step.lockB = 25 + page + r;
                    step.lockC = 60 + page;
                    step.lockD = -1;
                    step.lockE = -1;
                }
                bank.lanes[r][40 + page] = {48, 100, 60, true};
            }
        }
        p.tracks[t].selected = 15 - t;
    }
    p.song.enabled = true;
    p.song.length = 17;
    p.song.scenes[16].clips = {15, Scene::rest, 4, 12};
    p.save(file);
    const auto text = bytes(file);
    REQUIRE(schemaVersion(text) == 8);
    const auto doc = nlohmann::json::parse(text);
    CHECK(doc.at("patterns")[0].at("banks")[0].at("lanes")[0][0].size() == 15);
    CHECK(doc.at("patterns")[0].at("banks")[0].at("lanes")[0][40].size() == 12);
    CHECK(doc.at("patterns")[2].at("banks")[2].at("lanes")[0][0].size() == 13);
    CHECK(doc.at("patterns")[2].at("banks")[2].at("lanes")[0][40].size() == 12);
    const auto loaded = Project::load(file);
    CHECK(loaded == p);
    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    loaded.apply(engine);
    CHECK(Project::capture(engine) == p);
}

TEST_CASE("schema 8 rejects malformed new lock step lengths and values") {
    Folder folder;
    auto file = folder.dir / "bad-locks.fbproj";
    auto p = defaultProject();
    auto& synthStep = p.tracks[0].banks[0].lanes[0][0];
    synthStep.enabled = true;
    synthStep.lockC = 10;
    synthStep.lockD = 20;
    synthStep.lockE = 30;
    auto& drumStep = p.tracks[2].banks[0].lanes[0][0];
    drumStep.enabled = true;
    drumStep.lockC = 40;
    p.save(file);
    const auto base = bytes(file);
    REQUIRE(schemaVersion(base) == 8);
    const auto doc = nlohmann::json::parse(base);
    REQUIRE(doc.at("patterns")[0].at("banks")[0].at("lanes")[0][0].size() == 15);
    REQUIRE(doc.at("patterns")[2].at("banks")[0].at("lanes")[0][0].size() == 13);
    auto reject = [&](const nlohmann::json& bad) {
        std::ofstream(file, std::ios::binary) << bad.dump();
        CHECK_THROWS(Project::load(file));
    };
    auto resize = [](nlohmann::json& entry, size_t length) {
        while (entry.size() < length) entry.push_back(0);
        while (entry.size() > length) entry.erase(entry.size() - 1);
    };
    for (size_t length : {size_t(11), size_t(13), size_t(14), size_t(16), size_t(18)}) {
        auto bad = doc;
        resize(bad["patterns"][0]["banks"][0]["lanes"][0][0], length);
        reject(bad);
    }
    for (size_t length : {size_t(11), size_t(14), size_t(15), size_t(16)}) {
        auto bad = doc;
        resize(bad["patterns"][2]["banks"][0]["lanes"][0][0], length);
        reject(bad);
    }
    for (int field : {12, 13, 14}) {
        for (int value : {-2, 101}) {
            auto bad = doc;
            bad["patterns"][0]["banks"][0]["lanes"][0][0][field] = value;
            reject(bad);
        }
    }
    for (int value : {-2, 101}) {
        auto bad = doc;
        bad["patterns"][2]["banks"][0]["lanes"][0][0][12] = value;
        reject(bad);
    }
    auto missing = defaultProject();
    missing.tracks[0].selected = 4;
    missing.save(file);
    const auto shortLoaded = Project::load(file);
    CHECK(shortLoaded.tracks[0].banks[0].lanes[0][0].lockC == -1);
    CHECK(shortLoaded.tracks[0].banks[0].lanes[0][0].lockD == -1);
    CHECK(shortLoaded.tracks[0].banks[0].lanes[0][0].lockE == -1);

    for (int schema : {3, 4, 5, 6, 7}) {
        auto legacy = defaultProject();
        if (schema == 6) assignSample(legacy);
        if (schema == 7) expandSynth(legacy, 0, Poly::poly);
        legacy.save(file);
        auto legacyDoc = nlohmann::json::parse(bytes(file));
        if (schema == 3) {
            for (auto& track : legacyDoc["patterns"]) {
                for (auto& bank : track["banks"]) {
                    if (bank.is_null()) continue;
                    for (auto& lane : bank["lanes"])
                        for (auto& step : lane)
                            while (step.size() > 10) step.erase(step.size() - 1);
                }
            }
        }
        legacyDoc["schemaVersion"] = schema;
        std::ofstream(file, std::ios::binary) << legacyDoc.dump();
        CHECK_NOTHROW(Project::load(file));
        legacyDoc["patterns"][0]["banks"][0]["lanes"][0][0].push_back(10);
        legacyDoc["patterns"][0]["banks"][0]["lanes"][0][0].push_back(20);
        legacyDoc["patterns"][0]["banks"][0]["lanes"][0][0].push_back(30);
        std::ofstream(file, std::ios::binary) << legacyDoc.dump();
        CHECK_THROWS(Project::load(file));
    }

    auto invalid = p;
    invalid.tracks[2].banks[0].lanes[0][0].lockD = 10;
    CHECK_THROWS(invalid.save(file));
    invalid.tracks[2].banks[0].lanes[0][0].lockD = -1;
    invalid.tracks[2].banks[0].lanes[0][0].lockE = 10;
    CHECK_THROWS(invalid.save(file));
    invalid = p;
    invalid.tracks[0].banks[0].lanes[0][0].lockC = 101;
    CHECK_THROWS(invalid.save(file));
}

TEST_CASE("a full sixteen-pattern project fits the 4 MiB project limit while kits stay at 1 MiB") {
    Folder folder;
    auto file = folder.dir / "full.fbproj";
    auto p = defaultProject();
    for (int t = 0; t < 4; ++t) {
        auto& track = p.tracks[t];
        for (auto& bank : track.banks) {
            bank.length = Pattern::capacity;
            for (auto& lane : bank.lanes)
                for (int i = 0; i < Pattern::capacity; ++i)
                    lane[i] = {Pattern::maxNote, 127, 100, i % 2 == 0, i % 3 == 0, i % 5 == 0,
                               100, 4, 100, 100, -12, false, 100,
                               t < 2 ? 100 : -1, t < 2 ? 100 : -1};
        }
        track.selected = 15;
    }
    p.song.enabled = true;
    p.song.length = Song::capacity;
    for (int i = 0; i < Song::capacity; ++i)
        p.song.scenes[i] = {{15, 15, 15, 15}, 8, 128, true};
    p.save(file);
    const auto data = bytes(file);
    CHECK(data.size() > 1024 * 1024);
    CHECK(data.size() < 3 * 1024 * 1024);
    CHECK(data.size() <= 4 * 1024 * 1024);
    CHECK(schemaVersion(data) == 8);
    CHECK(nlohmann::json::parse(data).at("song").at("scenes").size() == Song::capacity);
    CHECK(Project::load(file) == p);
    std::ofstream(file, std::ios::binary) << std::string(4 * 1024 * 1024 + 1, ' ');
    CHECK_THROWS(Project::load(file));
    auto kit = folder.dir / "big.fbkit";
    std::ofstream(kit, std::ios::binary) << std::string(1024 * 1024 + 1, ' ');
    CHECK_THROWS(DrumPreset::load(kit, drums::Machine::laneCount(drums::Kit::round)));
}

TEST_CASE("encoded text parses and dumps unchanged for every schema") {
    Folder folder;
    auto file = folder.dir / "encoded.fbproj";
    auto all = defaultProject();
    expandSynth(all, 0, Poly::poly);
    expandSynth(all, 1, Poly::solo);
    assignSample(all);
    all.samples[0][0].name = "Kick \"08\" \\ \xC3\xA9.wav";
    for (int t = 0; t < 4; ++t) {
        for (int b = 0; b < Pattern::slots; ++b) {
            auto& bank = all.tracks[t].banks[b];
            bank.length = 16 + b % 5;
            bank.lanes[0][b].enabled = true;
            bank.lanes[0][b].note = Pattern::minNote + (b * 3 + t) % 61;
        }
        all.tracks[t].selected = 15;
    }
    all.song.enabled = true;
    all.song.length = 2;
    all.song.scenes[0].clips = {15, Scene::rest, 4, 10};
    all.song.scenes[1].clips = {Scene::rest, 7, 0, 15};
    all.save(file);
    auto text = bytes(file);
    REQUIRE(schemaVersion(text) == 8);
    CHECK(nlohmann::json::parse(text).dump() == text);

    for (int schema : {5, 6, 7}) {
        auto p = defaultProject();
        if (schema == 6) assignSample(p);
        if (schema == 7) expandSynth(p, 0, Poly::poly);
        p.save(file);
        text = bytes(file);
        REQUIRE(schemaVersion(text) == schema);
        CHECK(nlohmann::json::parse(text).dump() == text);
    }
}

TEST_CASE("invalid UTF-8 sample names fail before replacing a project file") {
    Folder folder;
    auto file = folder.dir / "keep.fbproj";
    for (bool pages : {false, true}) {
        auto p = defaultProject();
        assignSample(p);
        p.samples[0][0].name = std::string("bad\xff.wav");
        if (pages) p.tracks[0].selected = 4;
        std::ofstream(file, std::ios::binary) << "existing project";
        CHECK_THROWS(p.save(file));
        CHECK(bytes(file) == "existing project");
    }
}

TEST_CASE("schema 8 round trips track sends and rejects malformed values") {
    Folder folder;
    auto file = folder.dir / "sends.fbproj";
    auto p = defaultProject();
    p.tracks[0].delaySend = 25;
    p.tracks[1].reverbSend = 40;
    p.tracks[2].delaySend = 100;
    p.tracks[3].reverbSend = 1;
    p.save(file);
    const auto text = bytes(file);
    REQUIRE(schemaVersion(text) == 8);
    const auto doc = nlohmann::json::parse(text);
    const int expectedDelay[]{25, 0, 100, 0};
    const int expectedReverb[]{0, 40, 0, 1};
    for (int t = 0; t < 4; ++t) {
        const auto& track = doc.at("mixer").at("tracks")[t];
        REQUIRE(track.contains("delaySend"));
        REQUIRE(track.contains("reverbSend"));
        CHECK(track.at("delaySend") == expectedDelay[t]);
        CHECK(track.at("reverbSend") == expectedReverb[t]);
    }
    const auto loaded = Project::load(file);
    CHECK(loaded == p);
    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    loaded.apply(engine);
    CHECK(engine.tracks[2].delaySend.load() == 100);
    CHECK(engine.tracks[3].reverbSend.load() == 1);
    CHECK(Project::capture(engine) == p);

    auto reject = [&](const nlohmann::json& bad) {
        std::ofstream(file, std::ios::binary) << bad.dump();
        CHECK_THROWS(Project::load(file));
    };
    for (const char* key : {"delaySend", "reverbSend"}) {
        for (const auto& value : {nlohmann::json(-1), nlohmann::json(101), nlohmann::json("50"),
                                  nlohmann::json(true), nlohmann::json(nullptr), nlohmann::json(25.5)}) {
            auto bad = doc;
            bad["mixer"]["tracks"][0][key] = value;
            reject(bad);
        }
    }
    auto missing = doc;
    missing["mixer"]["tracks"][0].erase("delaySend");
    missing["mixer"]["tracks"][1].erase("reverbSend");
    std::ofstream(file, std::ios::binary) << missing.dump();
    const auto missingLoaded = Project::load(file);
    CHECK(missingLoaded.tracks[0].delaySend == 0);
    CHECK(missingLoaded.tracks[0].reverbSend == 0);
    CHECK(missingLoaded.tracks[1].reverbSend == 0);
    CHECK(missingLoaded.tracks[2].delaySend == 100);

    auto invalid = p;
    invalid.tracks[0].delaySend = -1;
    CHECK_THROWS(invalid.save(file));
    invalid.tracks[0].delaySend = 101;
    CHECK_THROWS(invalid.save(file));
    invalid = p;
    invalid.tracks[0].reverbSend = -1;
    CHECK_THROWS(invalid.save(file));
    invalid.tracks[0].reverbSend = 101;
    CHECK_THROWS(invalid.save(file));
}

TEST_CASE("sends select schema 8 and return to lower schemas byte-identically at zero") {
    Folder folder;
    auto file = folder.dir / "send-schema.fbproj";
    auto base = defaultProject();
    base.save(file);
    const auto clean5 = bytes(file);
    REQUIRE(schemaVersion(clean5) == 5);
    auto wet = base;
    wet.tracks[3].reverbSend = 1;
    wet.save(file);
    const auto wetText = bytes(file);
    CHECK(schemaVersion(wetText) == 8);
    CHECK(wetText.find("delaySend") != std::string::npos);
    CHECK(wetText.find("reverbSend") != std::string::npos);
    wet.tracks[3].reverbSend = 0;
    wet.save(file);
    CHECK(bytes(file) == clean5);

    auto base8 = base;
    base8.tracks[0].selected = 4;
    base8.save(file);
    const auto clean8 = bytes(file);
    REQUIRE(schemaVersion(clean8) == 8);
    CHECK(clean8.find("delaySend") == std::string::npos);
    CHECK(clean8.find("reverbSend") == std::string::npos);
    auto wet8 = base8;
    wet8.tracks[1].delaySend = 50;
    wet8.tracks[1].reverbSend = 60;
    wet8.save(file);
    CHECK(schemaVersion(bytes(file)) == 8);
    CHECK(nlohmann::json::parse(bytes(file)).at("mixer").at("tracks")[1].at("delaySend") == 50);
    CHECK(nlohmann::json::parse(bytes(file)).at("mixer").at("tracks")[0].at("delaySend") == 0);
    wet8.tracks[1].delaySend = 0;
    wet8.tracks[1].reverbSend = 0;
    wet8.save(file);
    CHECK(bytes(file) == clean8);

    for (int schema : {5, 6, 7}) {
        auto legacy = defaultProject();
        if (schema == 6) assignSample(legacy);
        if (schema == 7) expandSynth(legacy, 0, Poly::solo);
        auto withSend = legacy;
        withSend.tracks[2].delaySend = 30;
        withSend.save(file);
        CHECK(schemaVersion(bytes(file)) == 8);
        withSend.tracks[2].delaySend = 0;
        auto clean = legacy;
        clean.save(file);
        const auto lower = bytes(file);
        CHECK(schemaVersion(lower) == schema);
        CHECK(lower.find("delaySend") == std::string::npos);
        CHECK(lower.find("reverbSend") == std::string::npos);
        withSend.save(file);
        CHECK(bytes(file) == lower);
        auto doc = nlohmann::json::parse(lower);
        for (auto& track : doc["mixer"]["tracks"]) {
            track["delaySend"] = 44;
            track["reverbSend"] = 55;
        }
        std::ofstream(file, std::ios::binary) << doc.dump();
        const auto ignored = Project::load(file);
        CHECK(ignored == legacy);
        CHECK(ignored.tracks[0].delaySend == 0);
        CHECK(ignored.tracks[0].reverbSend == 0);
    }
}

TEST_CASE("golden fixtures from every schema load unchanged and save their recorded bytes") {
    struct Fixture {
        const char* name;
        int schema;
        int savedSchema;
        bool hasSamples;
    };
    const Fixture fixtures[]{
        {"schema1.fbproj", 1, 5, false},
        {"schema2.fbproj", 2, 5, false},
        {"schema3.fbproj", 3, 5, false},
        {"schema4.fbproj", 4, 5, false},
        {"schema5.fbproj", 5, 5, false},
        {"schema6.fbproj", 6, 6, true},
        {"schema7.fbproj", 7, 7, true},
        {"schema7-rc1.fbproj", 7, 7, true},
        {"schema8.fbproj", 8, 8, true},
        {"schema9.fbproj", 9, 9, true},
        {"schema9-chip.fbproj", 9, 9, true},
    };
    for (const auto& fixture : fixtures) {
        CAPTURE(fixture.name);
        const auto path = fixturePath(fixture.name);
        REQUIRE(fs::is_regular_file(path));
        const auto original = bytes(path);
        REQUIRE(schemaVersion(original) == fixture.schema);
        const auto loaded = Project::load(path);
        CHECK(bytes(path) == original);
        CHECK(loaded.samples[0][0].assigned() == fixture.hasSamples);
        CHECK_FALSE(loaded.missing());
        const auto expected = Project::load(path.string() + ".expected");
        CHECK(loaded == expected);
        Folder folder;
        const auto saved = folder.dir / fixture.name;
        loaded.save(saved);
        const auto written = normalisedAppVersion(bytes(saved));
        REQUIRE(schemaVersion(written) == fixture.savedSchema);
        const auto recorded = bytes(path.string() + ".expected");
        CHECK(written == recorded);
    }
}

TEST_CASE("older schema fixtures ignore later fields and reject their own malformed data with stable messages") {
    Folder folder;
    const auto file = folder.dir / "mutated.fbproj";
    auto fixtureDoc = [](const char* name) {
        return nlohmann::json::parse(bytes(fixturePath(name)));
    };
    auto store = [&](const nlohmann::json& doc) {
        std::ofstream(file, std::ios::binary) << doc.dump();
        return doc;
    };
    auto loadFailure = [&](const nlohmann::json& doc, const std::string& message) {
        store(doc);
        try {
            (void)Project::load(file);
            FAIL("expected rejection: " << message);
        } catch (const std::exception& error) {
            CHECK(std::string(error.what()) == message);
        }
    };
    // Schema 1 ignores later top-level and pattern fields, including bad types.
    const auto schema1 = Project::load(fixturePath("schema1.fbproj"));
    auto doc = fixtureDoc("schema1.fbproj");
    doc["sound"] = 42;
    doc["song"] = {{"enabled", true}};
    doc["midiCC"] = "ignored";
    doc["transport"]["swing"] = "ignored";
    doc["transport"]["seed"] = nlohmann::json::array();
    for (auto& track : doc["patterns"]) {
        track["resolution"] = "ignored";
        track["voicing"] = 9;
    }
    store(doc);
    CHECK(Project::load(file) == schema1);
    doc = fixtureDoc("schema1.fbproj");
    doc["effects"] = nlohmann::json::array({1});
    loadFailure(doc, "Unexpected effect data in a version 1 file.");
    doc = fixtureDoc("schema1.fbproj");
    doc["automation"] = nlohmann::json::array({1});
    loadFailure(doc, "Unexpected effect data in a version 1 file.");
    doc = fixtureDoc("schema1.fbproj");
    doc["assetReferences"] = nlohmann::json::array({1});
    loadFailure(doc, "Unexpected assets in legacy project.");
    doc = fixtureDoc("schema1.fbproj");
    doc["patterns"][0]["banks"][0]["lanes"][0][0].push_back(0);
    loadFailure(doc, "Wrong number of tracks, patterns, rows or steps.");

    // Schema 5 ignores later send and voicing fields, even with wrong types.
    const auto schema5 = Project::load(fixturePath("schema5.fbproj"));
    doc = fixtureDoc("schema5.fbproj");
    for (auto& track : doc["mixer"]["tracks"]) {
        track["delaySend"] = "ignored";
        track["reverbSend"] = 200;
    }
    for (auto& track : doc["patterns"])
        track["voicing"] = "ignored";
    store(doc);
    CHECK(Project::load(file) == schema5);
    doc = fixtureDoc("schema2.fbproj");
    doc["patterns"][0]["banks"][0]["lanes"][0][0].push_back(0);
    loadFailure(doc, "Wrong number of tracks, patterns, rows or steps.");
    doc = fixtureDoc("schema2.fbproj");
    doc["assetReferences"] = nlohmann::json::array({1});
    loadFailure(doc, "Unexpected assets in legacy project.");
    doc = fixtureDoc("schema2.fbproj");
    doc["transport"]["swing"] = 76;
    loadFailure(doc, "Out of range project integer.");

    auto clipBounds = [&](const char* name) {
        auto bad = fixtureDoc(name);
        bad["song"]["scenes"][0]["clips"][0] = 5;
        loadFailure(bad, "Out of range project integer.");
    };
    for (const char* name : {"schema3.fbproj", "schema4.fbproj", "schema5.fbproj",
                             "schema6.fbproj", "schema7.fbproj"})
        clipBounds(name);
    doc = fixtureDoc("schema3.fbproj");
    doc["song"]["scenes"].push_back(doc["song"]["scenes"][0]);
    loadFailure(doc, "Wrong number of tracks, patterns, rows or steps.");
    doc = fixtureDoc("schema4.fbproj");
    doc["patterns"][0]["resolution"] = 4;
    loadFailure(doc, "Out of range project integer.");
    doc = fixtureDoc("schema5.fbproj");
    doc["patterns"][0]["selected"] = 4;
    loadFailure(doc, "Out of range project integer.");
    doc = fixtureDoc("schema5.fbproj");
    doc["patterns"][0]["banks"][0] = nullptr;
    loadFailure(doc, "Invalid pattern entry.");
    doc = fixtureDoc("schema5.fbproj");
    doc["patterns"][0]["banks"][0]["lanes"][0][0].push_back(10);
    loadFailure(doc, "Wrong number of tracks, patterns, rows or steps.");
    doc = fixtureDoc("schema5.fbproj");
    doc["assetReferences"] = nlohmann::json::array({1});
    loadFailure(doc, "Unexpected assets in legacy project.");
    doc = fixtureDoc("schema6.fbproj");
    doc["assetReferences"] = nlohmann::json::array();
    loadFailure(doc, "Sample project needs assignments.");
    doc = fixtureDoc("schema6.fbproj");
    doc["patterns"][0]["selected"] = 4;
    loadFailure(doc, "Out of range project integer.");
    doc = fixtureDoc("schema7.fbproj");
    doc["patterns"][0]["banks"][0] = nullptr;
    loadFailure(doc, "Invalid pattern entry.");
    doc = fixtureDoc("schema7.fbproj");
    doc["patterns"][0]["banks"][0]["lanes"][0][0].push_back(10);
    loadFailure(doc, "Wrong number of tracks, patterns, rows or steps.");
    doc = fixtureDoc("schema7.fbproj");
    doc["patterns"][0]["selected"] = 4;
    loadFailure(doc, "Out of range project integer.");

    // Schema 7 may omit sample assignments; schema 8 keeps its optional pages,
    // long song, long/short lock steps, sends and null banks.
    doc = fixtureDoc("schema7.fbproj");
    doc["assetReferences"] = nlohmann::json::array();
    store(doc);
    const auto empty7 = Project::load(file);
    CHECK_FALSE(empty7.samples[0][0].assigned());

    // Unsupported versions include zero, negatives, fractions, strings and huge numbers.
    for (const auto& version : {nlohmann::json(0), nlohmann::json(10), nlohmann::json(-1),
                                nlohmann::json(1.5), nlohmann::json("5"), nlohmann::json(true),
                                nlohmann::json(18446744073709551615ull)}) {
        doc = fixtureDoc("schema5.fbproj");
        doc["schemaVersion"] = version;
        loadFailure(doc, "Unsupported project version. Open this file with its original version of Natterjack.");
    }
    doc = fixtureDoc("schema5.fbproj");
    doc["song"]["scenes"].push_back(doc["song"]["scenes"][0]);
    loadFailure(doc, "Wrong number of tracks, patterns, rows or steps.");
}

namespace {
using LimitJson = nlohmann::json;

void writeJsonFile(const fs::path& file, const LimitJson& doc) {
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out << doc.dump();
}

bool projectLoadsJson(const fs::path& file, const LimitJson& doc) {
    writeJsonFile(file, doc);
    try {
        (void)Project::load(file);
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

bool kitLoadsJson(const fs::path& file, const LimitJson& doc, int rows) {
    writeJsonFile(file, doc);
    try {
        (void)DrumPreset::load(file, rows);
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

LimitJson withValue(const LimitJson& base, const std::string& path, int value) {
    auto doc = base;
    doc[LimitJson::json_pointer(path)] = value;
    return doc;
}

void resizeLimitArray(LimitJson& node, int target) {
    while (int(node.size()) > target) node.erase(node.size() - 1);
    while (int(node.size()) < target) {
        if (node.empty()) node.push_back(0);
        else node.push_back(node.back());
    }
}

LimitJson withArraySize(const LimitJson& base, const std::string& path, int target) {
    auto doc = base;
    auto& node = doc.at(LimitJson::json_pointer(path));
    REQUIRE(node.is_array());
    resizeLimitArray(node, target);
    return doc;
}

void checkProjectRange(const fs::path& file, const LimitJson& base, const std::string& path,
                       int low, int high) {
    for (const int value : {low, high}) {
        CAPTURE(path); CAPTURE(value);
        CHECK(projectLoadsJson(file, withValue(base, path, value)));
    }
    for (const int value : {low - 1, high + 1}) {
        CAPTURE(path); CAPTURE(value);
        CHECK_FALSE(projectLoadsJson(file, withValue(base, path, value)));
    }
}

void checkProjectAutomation(const fs::path& file, const LimitJson& base,
                            const std::string& path, int low, int high) {
    for (const int value : {-99, low, high}) {
        CAPTURE(path); CAPTURE(value);
        CHECK(projectLoadsJson(file, withValue(base, path, value)));
    }
    for (const int value : {-100, low - 1, high + 1}) {
        CAPTURE(path); CAPTURE(value);
        CHECK_FALSE(projectLoadsJson(file, withValue(base, path, value)));
    }
}

void checkKitRange(const fs::path& file, const LimitJson& base, int rows,
                   const std::string& path, int low, int high) {
    for (const int value : {low, high}) {
        CAPTURE(rows); CAPTURE(path); CAPTURE(value);
        CHECK(kitLoadsJson(file, withValue(base, path, value), rows));
    }
    for (const int value : {low - 1, high + 1}) {
        CAPTURE(rows); CAPTURE(path); CAPTURE(value);
        CHECK_FALSE(kitLoadsJson(file, withValue(base, path, value), rows));
    }
}

void checkProjectArray(const fs::path& file, const LimitJson& base, const std::string& path,
                       int expected) {
    const auto& original = base.at(LimitJson::json_pointer(path));
    REQUIRE(original.is_array());
    REQUIRE(int(original.size()) == expected);
    if (expected > 0) {
        CAPTURE(path); CAPTURE(expected - 1);
        CHECK_FALSE(projectLoadsJson(file, withArraySize(base, path, expected - 1)));
    }
    CAPTURE(path); CAPTURE(expected + 1);
    CHECK_FALSE(projectLoadsJson(file, withArraySize(base, path, expected + 1)));
}

void checkKitArray(const fs::path& file, const LimitJson& base, int rows,
                   const std::string& path, int expected) {
    const auto& original = base.at(LimitJson::json_pointer(path));
    REQUIRE(original.is_array());
    REQUIRE(int(original.size()) == expected);
    if (expected > 0) {
        CAPTURE(rows); CAPTURE(path); CAPTURE(expected - 1);
        CHECK_FALSE(kitLoadsJson(file, withArraySize(base, path, expected - 1), rows));
    }
    CAPTURE(rows); CAPTURE(path); CAPTURE(expected + 1);
    CHECK_FALSE(kitLoadsJson(file, withArraySize(base, path, expected + 1), rows));
}

LimitJson sampleReference(int kit, int row, int start = 0, int end = 10000) {
    return {{"kit", kit}, {"row", row}, {"id", 7}, {"name", "sample.wav"},
            {"start", start}, {"end", end}, {"attack", 1}, {"fade", 1},
            {"gain", 0}, {"normalize", false}};
}

LimitJson minimalKit(int rows) {
    LimitJson tones = LimitJson::array();
    for (int row = 0; row < rows; ++row)
        tones.push_back(LimitJson::array({0, 100, 80, 0, false}));
    return {{"freeBirthKit", 1}, {"assetReferences", LimitJson::array()}, {"tones", tones}};
}

LimitJson compactSchema8(const LimitJson& fixture) {
    auto doc = fixture;
    for (int track = 0; track < 4; ++track) {
        auto& pattern = doc["patterns"][track];
        for (int bank = 0; bank < 16; ++bank) pattern["banks"][bank] = nullptr;
        pattern["selected"] = 0;
        pattern["resolution"] = 0;
        pattern["voicing"] = 0;
    }
    return doc;
}

LimitJson schema8Bank(const LimitJson& compact, int track, int voicing, int rows) {
    auto doc = compact;
    auto& pattern = doc["patterns"][track];
    pattern["voicing"] = voicing;
    LimitJson lanes = LimitJson::array();
    for (int row = 0; row < rows; ++row) {
        LimitJson lane = LimitJson::array();
        for (int step = 0; step < 64; ++step)
            lane.push_back(LimitJson::array({36, 100, 60, false, false, false, 100, 1, -1, -1, 0, false}));
        lanes.push_back(std::move(lane));
    }
    pattern["banks"][0] = LimitJson{{"lanes", std::move(lanes)}, {"length", 16}};
    return doc;
}
}

TEST_CASE("project and kit field limits accept boundaries and reject adjacent values and array sizes") {
    Folder folder;
    const auto projectFile = folder.dir / "limits.fbproj";
    const auto kitFile = folder.dir / "limits.fbkit";

    for (const int rows : {13, 11}) {
        CAPTURE(rows);
        const auto base = minimalKit(rows);
        REQUIRE(kitLoadsJson(kitFile, base, rows));
        checkKitRange(kitFile, base, rows, "/freeBirthKit", 1, 1);
        checkKitArray(kitFile, base, rows, "/tones", rows);
        for (int row = 0; row < rows; ++row) {
            const auto tone = "/tones/" + std::to_string(row);
            checkKitArray(kitFile, base, rows, tone, 5);
            checkKitRange(kitFile, base, rows, tone + "/0", -12, 12);
            checkKitRange(kitFile, base, rows, tone + "/1", 20, 200);
            checkKitRange(kitFile, base, rows, tone + "/2", 0, 100);
            checkKitRange(kitFile, base, rows, tone + "/3", 0, 90);
        }
        auto one = base;
        one["assetReferences"] = LimitJson::array({sampleReference(0, 0)});
        REQUIRE(kitLoadsJson(kitFile, one, rows));
        checkKitRange(kitFile, one, rows, "/assetReferences/0/kit", 0, 0);
        checkKitRange(kitFile, one, rows, "/assetReferences/0/row", 0, rows - 1);
        checkKitRange(kitFile, one, rows, "/assetReferences/0/start", 0, 9999);
        checkKitRange(kitFile, one, rows, "/assetReferences/0/end", 1, 10000);
        checkKitRange(kitFile, one, rows, "/assetReferences/0/attack", 1, 500);
        checkKitRange(kitFile, one, rows, "/assetReferences/0/fade", 1, 1000);
        checkKitRange(kitFile, one, rows, "/assetReferences/0/gain", -36, 12);
        auto badId = one;
        badId["assetReferences"][0]["id"] = 0;
        CHECK_FALSE(kitLoadsJson(kitFile, badId, rows));
        LimitJson refs = LimitJson::array();
        for (int row = 0; row < rows; ++row) refs.push_back(sampleReference(0, row));
        auto maxRefs = base;
        maxRefs["assetReferences"] = refs;
        REQUIRE(kitLoadsJson(kitFile, maxRefs, rows));
        refs.push_back(sampleReference(0, 0));
        auto tooMany = maxRefs;
        tooMany["assetReferences"] = refs;
        CHECK_FALSE(kitLoadsJson(kitFile, tooMany, rows));
        auto fewer = maxRefs;
        fewer["assetReferences"].erase(rows - 1);
        CHECK(kitLoadsJson(kitFile, fewer, rows));
        CHECK_FALSE(kitLoadsJson(kitFile, base, rows == 13 ? 11 : 13));
    }

    const auto fixture8 = LimitJson::parse(bytes(fixturePath("schema8.fbproj")));
    const auto base8 = compactSchema8(fixture8);
    REQUIRE(projectLoadsJson(projectFile, base8));
    checkProjectRange(projectFile, base8, "/transport/bpm", 40, 300);
    checkProjectRange(projectFile, base8, "/transport/swing", 50, 75);
    checkProjectRange(projectFile, base8, "/transport/seed", 1, 99999);
    checkProjectRange(projectFile, base8, "/mixer/masterDb", -60, -12);
    checkProjectRange(projectFile, base8, "/effects/division", 1, 4);
    static constexpr int fxLimits[8][2]{{0, 100}, {-12, 12}, {-12, 12}, {-12, 12},
                                        {0, 100}, {0, 85}, {0, 100}, {0, 100}};
    for (int index = 0; index < 8; ++index) {
        checkProjectRange(projectFile, base8, "/effects/values/" + std::to_string(index),
                          fxLimits[index][0], fxLimits[index][1]);
        checkProjectAutomation(projectFile, base8, "/automation/" + std::to_string(index) + "/0",
                               fxLimits[index][0], fxLimits[index][1]);
    }
    static constexpr int busLimits[13][2]{{0, 30}, {0, 100}, {0, 100}, {1, 50}, {0, 100},
                                           {0, 100}, {-48, 0}, {1, 20}, {1, 100}, {10, 800},
                                           {0, 12}, {0, 100}, {0, 2}};
    for (int index = 0; index < 13; ++index)
        checkProjectRange(projectFile, base8, "/sound/bus/" + std::to_string(index),
                          busLimits[index][0], busLimits[index][1]);
    static constexpr int voiceLimits[6][2]{{0, 100}, {0, 100}, {-50, 50},
                                           {15, 85}, {1, 120}, {0, 100}};
    for (int track = 0; track < 2; ++track)
        for (int index = 0; index < 6; ++index)
            checkProjectRange(projectFile, base8,
                              "/sound/voices/" + std::to_string(track) + "/" + std::to_string(index),
                              voiceLimits[index][0], voiceLimits[index][1]);
    static constexpr int acidLimits[10][2]{{40, 10000}, {0, 100}, {0, 100}, {20, 1200}, {0, 100},
                                           {5, 400}, {-100, 100}, {0, 100}, {0, 100}, {0, 1}};
    for (int track = 0; track < 2; ++track)
        for (int index = 0; index < 10; ++index)
            checkProjectRange(projectFile, base8,
                              "/instruments/acid/" + std::to_string(track) + "/" + std::to_string(index),
                              acidLimits[index][0], acidLimits[index][1]);
    for (int kit = 0; kit < 2; ++kit) {
        const int rows = kit == 0 ? 13 : 11;
        for (int row = 0; row < rows; ++row) {
            const auto tone = "/instruments/kits/" + std::to_string(kit) + "/" + std::to_string(row);
            checkProjectArray(projectFile, base8, tone, 5);
            checkProjectRange(projectFile, base8, tone + "/0", -12, 12);
            checkProjectRange(projectFile, base8, tone + "/1", 20, 200);
            checkProjectRange(projectFile, base8, tone + "/2", 0, 100);
            checkProjectRange(projectFile, base8, tone + "/3", 0, 90);
        }
    }
    for (int track = 0; track < 4; ++track) {
        const auto mixer = "/mixer/tracks/" + std::to_string(track);
        checkProjectRange(projectFile, base8, mixer + "/gainDb", -60, 6);
        checkProjectRange(projectFile, base8, mixer + "/pan", -100, 100);
        checkProjectRange(projectFile, base8, mixer + "/delaySend", 0, 100);
        checkProjectRange(projectFile, base8, mixer + "/reverbSend", 0, 100);
        const auto pattern = "/patterns/" + std::to_string(track);
        checkProjectRange(projectFile, base8, pattern + "/resolution", 0, 3);
        checkProjectRange(projectFile, base8, pattern + "/selected", 0, 15);
        checkProjectRange(projectFile, base8, pattern + "/voicing", 0, track < 2 ? 2 : 0);
        checkProjectArray(projectFile, base8, pattern + "/banks", 16);
    }
    checkProjectArray(projectFile, base8, "/patterns", 4);
    checkProjectArray(projectFile, base8, "/midiCC", 16);
    for (int index = 0; index < 16; ++index)
        checkProjectRange(projectFile, base8, "/midiCC/" + std::to_string(index), -1, 2047);
    checkProjectArray(projectFile, base8, "/effects/values", 8);
    checkProjectArray(projectFile, base8, "/automation", 8);
    for (int lane = 0; lane < 8; ++lane)
        checkProjectArray(projectFile, base8, "/automation/" + std::to_string(lane), 16);
    checkProjectArray(projectFile, base8, "/sound/bus", 13);
    checkProjectArray(projectFile, base8, "/sound/voices", 2);
    for (int track = 0; track < 2; ++track) {
        checkProjectArray(projectFile, base8, "/sound/voices/" + std::to_string(track), 6);
        checkProjectArray(projectFile, base8, "/instruments/acid", 2);
        checkProjectArray(projectFile, base8, "/instruments/acid/" + std::to_string(track), 10);
    }
    checkProjectArray(projectFile, base8, "/instruments/kits", 2);
    checkProjectArray(projectFile, base8, "/instruments/kits/0", 13);
    checkProjectArray(projectFile, base8, "/instruments/kits/1", 11);
    checkProjectArray(projectFile, base8, "/mixer/tracks", 4);
    checkProjectArray(projectFile, base8, "/song/scenes/0/clips", 4);

    auto singleRef8 = base8;
    singleRef8["assetReferences"] = LimitJson::array({sampleReference(0, 0)});
    REQUIRE(projectLoadsJson(projectFile, singleRef8));
    checkProjectRange(projectFile, singleRef8, "/assetReferences/0/kit", 0, 1);
    checkProjectRange(projectFile, singleRef8, "/assetReferences/0/row", 0, 12);
    checkProjectRange(projectFile, singleRef8, "/assetReferences/0/start", 0, 9999);
    checkProjectRange(projectFile, singleRef8, "/assetReferences/0/end", 1, 10000);
    checkProjectRange(projectFile, singleRef8, "/assetReferences/0/attack", 1, 500);
    checkProjectRange(projectFile, singleRef8, "/assetReferences/0/fade", 1, 1000);
    checkProjectRange(projectFile, singleRef8, "/assetReferences/0/gain", -36, 12);
    auto kit1Ref = singleRef8;
    kit1Ref["assetReferences"][0]["kit"] = 1;
    REQUIRE(projectLoadsJson(projectFile, kit1Ref));
    checkProjectRange(projectFile, kit1Ref, "/assetReferences/0/row", 0, 10);
    auto zeroId = singleRef8;
    zeroId["assetReferences"][0]["id"] = 0;
    CHECK_FALSE(projectLoadsJson(projectFile, zeroId));
    LimitJson allRefs = LimitJson::array();
    for (int row = 0; row < 13; ++row) allRefs.push_back(sampleReference(0, row));
    for (int row = 0; row < 11; ++row) allRefs.push_back(sampleReference(1, row));
    auto maxProjectRefs = base8;
    maxProjectRefs["assetReferences"] = allRefs;
    REQUIRE(projectLoadsJson(projectFile, maxProjectRefs));
    while (allRefs.size() < 27) allRefs.push_back(sampleReference(0, 0));
    auto tooManyProjectRefs = base8;
    tooManyProjectRefs["assetReferences"] = allRefs;
    CHECK_FALSE(projectLoadsJson(projectFile, tooManyProjectRefs));

    auto base9 = base8;
    base9["schemaVersion"] = 9;
    for (auto& track : base9["mixer"]["tracks"])
        track["crunch"] = LimitJson::array({0, 2, 0, 0, 0, 1, 0});
    REQUIRE(projectLoadsJson(projectFile, base9));
    static constexpr int crunchLimits[7][2]{{0, 2}, {0, 5}, {0, 24}, {-12, 12},
                                            {-12, 12}, {0, 1}, {0, 100}};
    for (int track = 0; track < 4; ++track) {
        const auto crunch = "/mixer/tracks/" + std::to_string(track) + "/crunch";
        checkProjectArray(projectFile, base9, crunch, 7);
        for (int index = 0; index < 7; ++index)
            checkProjectRange(projectFile, base9, crunch + "/" + std::to_string(index),
                              crunchLimits[index][0], crunchLimits[index][1]);
    }

    auto longSong = base8;
    longSong["song"]["length"] = 1;
    while (longSong["song"]["scenes"].size() < 64)
        longSong["song"]["scenes"].push_back(longSong["song"]["scenes"][0]);
    REQUIRE(projectLoadsJson(projectFile, longSong));
    checkProjectRange(projectFile, longSong, "/song/length", 1, 64);
    auto shortSong = longSong;
    resizeLimitArray(shortSong["song"]["scenes"], 16);
    REQUIRE(projectLoadsJson(projectFile, shortSong));
    auto tooFewScenes = shortSong;
    resizeLimitArray(tooFewScenes["song"]["scenes"], 15);
    CHECK_FALSE(projectLoadsJson(projectFile, tooFewScenes));
    auto tooManyScenes = longSong;
    tooManyScenes["song"]["scenes"].push_back(tooManyScenes["song"]["scenes"][0]);
    CHECK_FALSE(projectLoadsJson(projectFile, tooManyScenes));
    checkProjectRange(projectFile, longSong, "/song/scenes/0/bars", 1, 8);
    checkProjectRange(projectFile, longSong, "/song/scenes/0/steps", 0, 128);
    checkProjectRange(projectFile, longSong, "/song/scenes/0/clips/0", -1, 15);

    for (int track = 0; track < 4; ++track) {
        const int voicing = track < 2 ? 1 : 0;
        const int rows = track < 2 ? 4 : (track == 2 ? 13 : 11);
        auto bank = schema8Bank(base8, track, voicing, rows);
        REQUIRE(projectLoadsJson(projectFile, bank));
        checkProjectRange(projectFile, bank, "/patterns/" + std::to_string(track) + "/banks/0/length",
                          1, 64);
        checkProjectArray(projectFile, bank, "/patterns/" + std::to_string(track) + "/banks/0/lanes",
                          rows);
        checkProjectArray(projectFile, bank,
                          "/patterns/" + std::to_string(track) + "/banks/0/lanes/0", 64);
        const auto step = "/patterns/" + std::to_string(track) + "/banks/0/lanes/0/0";
        checkProjectRange(projectFile, bank, step + "/0", 24, 84);
        checkProjectRange(projectFile, bank, step + "/1", 1, 127);
        checkProjectRange(projectFile, bank, step + "/2", 1, 100);
        checkProjectRange(projectFile, bank, step + "/6", 0, 100);
        checkProjectRange(projectFile, bank, step + "/7", 1, 4);
        checkProjectRange(projectFile, bank, step + "/8", -1, 100);
        checkProjectRange(projectFile, bank, step + "/9", -1, 100);
        checkProjectRange(projectFile, bank, step + "/10", -12, 12);
        auto shortStep = bank;
        shortStep[LimitJson::json_pointer(step)].erase(11);
        CHECK_FALSE(projectLoadsJson(projectFile, shortStep));
        auto step13 = bank;
        step13[LimitJson::json_pointer(step)].push_back(-1);
        auto step14 = step13;
        step14[LimitJson::json_pointer(step)].push_back(-1);
        if (track < 2) {
            CHECK_FALSE(projectLoadsJson(projectFile, step13));
            CHECK_FALSE(projectLoadsJson(projectFile, step14));
            auto longStep = step14;
            longStep[LimitJson::json_pointer(step)].push_back(-1);
            REQUIRE(projectLoadsJson(projectFile, longStep));
            checkProjectRange(projectFile, longStep, step + "/12", -1, 100);
            checkProjectRange(projectFile, longStep, step + "/13", -1, 100);
            checkProjectRange(projectFile, longStep, step + "/14", -1, 100);
            auto tooLong = longStep;
            tooLong[LimitJson::json_pointer(step)].push_back(-1);
            CHECK_FALSE(projectLoadsJson(projectFile, tooLong));
        } else {
            REQUIRE(projectLoadsJson(projectFile, step13));
            checkProjectRange(projectFile, step13, step + "/12", -1, 100);
            CHECK_FALSE(projectLoadsJson(projectFile, step14));
        }
    }
    auto mono8 = schema8Bank(base8, 0, 0, 1);
    REQUIRE(projectLoadsJson(projectFile, mono8));
    checkProjectArray(projectFile, mono8, "/patterns/0/banks/0/lanes", 1);
    auto solo8 = schema8Bank(base8, 1, 2, 4);
    REQUIRE(projectLoadsJson(projectFile, solo8));
    checkProjectArray(projectFile, solo8, "/patterns/1/banks/0/lanes", 4);

    for (int schema = 1; schema <= 7; ++schema) {
        CAPTURE(schema);
        const auto fixtureFile = fs::path(NATTERJACK_FIXTURE_DIR) / ("schema" + std::to_string(schema) + ".fbproj");
        const auto base = LimitJson::parse(bytes(fixtureFile));
        REQUIRE(projectLoadsJson(projectFile, base));
        checkProjectArray(projectFile, base, "/patterns", 4);
        checkProjectArray(projectFile, base, "/patterns/0/banks", 4);
        checkProjectRange(projectFile, base, "/patterns/0/selected", 0, 3);
        checkProjectRange(projectFile, base, "/patterns/0/banks/0/length", 1, 64);
        const int laneRows[4] = {schema == 7 ? 4 : 1, schema == 7 ? 4 : 1, 13, 11};
        for (int track : {0, 2, 3}) {
            checkProjectArray(projectFile, base,
                              "/patterns/" + std::to_string(track) + "/banks/0/lanes", laneRows[track]);
            checkProjectArray(projectFile, base,
                              "/patterns/" + std::to_string(track) + "/banks/0/lanes/0", 64);
        }
        const int stepSize = schema == 1 ? 6 : (schema <= 3 ? 10 : 12);
        const std::string step = "/patterns/0/banks/0/lanes/0/0";
        for (int delta : {-1, 1}) {
            CAPTURE(delta);
            CHECK_FALSE(projectLoadsJson(projectFile,
                                         withArraySize(base, step, stepSize + delta)));
        }
        if (schema <= 5)
            checkProjectArray(projectFile, base, "/assetReferences", 0);
        if (schema == 1) {
            checkProjectArray(projectFile, base, "/effects", 0);
            checkProjectArray(projectFile, base, "/automation", 0);
            checkProjectRange(projectFile, base, step + "/0", 24, 84);
            checkProjectRange(projectFile, base, step + "/1", 1, 127);
            checkProjectRange(projectFile, base, step + "/2", 1, 100);
            checkProjectRange(projectFile, base, "/transport/bpm", 40, 300);
        }
        if (schema == 2) {
            checkProjectRange(projectFile, base, step + "/6", 0, 100);
            checkProjectRange(projectFile, base, step + "/7", 1, 4);
            checkProjectRange(projectFile, base, step + "/8", -1, 100);
            checkProjectRange(projectFile, base, step + "/9", -1, 100);
            checkProjectRange(projectFile, base, "/transport/swing", 50, 75);
            checkProjectRange(projectFile, base, "/transport/seed", 1, 99999);
            checkProjectRange(projectFile, base, "/effects/division", 1, 4);
            checkProjectRange(projectFile, base, "/effects/values/0", 0, 100);
            checkProjectAutomation(projectFile, base, "/automation/0/0", 0, 100);
        }
        if (schema == 3) {
            checkProjectRange(projectFile, base, "/midiCC/0", -1, 2047);
            checkProjectArray(projectFile, base, "/midiCC", 16);
        }
        if (schema >= 3) {
            checkProjectRange(projectFile, base, "/song/length", 1, 16);
            checkProjectArray(projectFile, base, "/song/scenes", 16);
            checkProjectRange(projectFile, base, "/song/scenes/0/bars", 1, 8);
            checkProjectArray(projectFile, base, "/song/scenes/0/clips", 4);
            checkProjectRange(projectFile, base, "/song/scenes/0/clips/0", 0, 4);
            if (schema >= 4)
                checkProjectRange(projectFile, base, "/song/scenes/0/steps", 0, 128);
        }
        if (schema == 4) {
            checkProjectRange(projectFile, base, step + "/10", -12, 12);
            checkProjectRange(projectFile, base, "/patterns/0/resolution", 0, 3);
        }
        if (schema == 5) {
            checkProjectRange(projectFile, base, "/sound/bus/6", -48, 0);
            checkProjectRange(projectFile, base, "/sound/voices/0/2", -50, 50);
        }
        if (schema == 6) {
            auto refs = base;
            refs["assetReferences"] = LimitJson::array({sampleReference(0, 0)});
            REQUIRE(projectLoadsJson(projectFile, refs));
            checkProjectRange(projectFile, refs, "/assetReferences/0/kit", 0, 1);
            checkProjectRange(projectFile, refs, "/assetReferences/0/row", 0, 12);
            checkProjectRange(projectFile, refs, "/assetReferences/0/start", 0, 9999);
            checkProjectRange(projectFile, refs, "/assetReferences/0/end", 1, 10000);
            checkProjectRange(projectFile, refs, "/assetReferences/0/attack", 1, 500);
            checkProjectRange(projectFile, refs, "/assetReferences/0/fade", 1, 1000);
            checkProjectRange(projectFile, refs, "/assetReferences/0/gain", -36, 12);
            auto empty = base;
            empty["assetReferences"] = LimitJson::array();
            CHECK_FALSE(projectLoadsJson(projectFile, empty));
        }
        if (schema == 7) {
            CHECK(projectLoadsJson(projectFile, withValue(base, "/patterns/0/voicing", 2)));
            CHECK_FALSE(projectLoadsJson(projectFile, withValue(base, "/patterns/0/voicing", -1)));
            CHECK_FALSE(projectLoadsJson(projectFile, withValue(base, "/patterns/0/voicing", 3)));
            checkProjectRange(projectFile, base, "/patterns/2/voicing", 0, 0);
            checkProjectRange(projectFile, base, "/patterns/3/voicing", 0, 0);
            auto mono7 = base;
            mono7["patterns"][0]["voicing"] = 0;
            for (int bank = 0; bank < 4; ++bank) {
                LimitJson lane = LimitJson::array();
                lane.push_back(mono7["patterns"][0]["banks"][bank]["lanes"][0]);
                mono7["patterns"][0]["banks"][bank]["lanes"] = std::move(lane);
            }
            REQUIRE(projectLoadsJson(projectFile, mono7));
            checkProjectArray(projectFile, mono7, "/patterns/0/banks/0/lanes", 1);
            CHECK_FALSE(projectLoadsJson(projectFile, withValue(mono7, "/patterns/0/voicing", -1)));
            auto empty = base;
            empty["assetReferences"] = LimitJson::array();
            CHECK(projectLoadsJson(projectFile, empty));
        }
    }
}

TEST_CASE("sample display names never choose paths outside the project folder") {
    Folder folder;
    const auto nested = folder.dir / "nested";
    REQUIRE(fs::create_directory(nested));
    auto project = defaultProject();
    project.samples[0][0] = drums::Sample::create("Original.wav", 8000, {0.5f, -0.5f});
    project.samples[0][0].name = "../outside.wav";
    const auto id = project.samples[0][0].id;
    const auto file = nested / "names.fbproj";
    project.save(file);
    CHECK(fs::is_regular_file(nested / "Natterjack Samples" / drums::Sample::filename(id)));
    CHECK_FALSE(fs::exists(folder.dir / "outside.wav"));
    const auto loaded = Project::load(file);
    CHECK(loaded == project);
    CHECK(loaded.samples[0][0].audio);
}

TEST_CASE("schema 9 round trips Crunch settings and selects the lowest fitting schema") {
    Folder folder;
    auto file = folder.dir / "crunch.fbproj";
    auto p = defaultProject();
    p.save(file);
    const auto clean5 = bytes(file);
    REQUIRE(schemaVersion(clean5) == 5);

    const auto varied = [] {
        fx::Crunch::Settings s;
        s.values = {2, 4, 17, -9, 11, 0, 63};
        return s;
    }();
    p.tracks[0].crunch = varied;
    p.tracks[1].crunch.values = {1, 5, 24, 12, -12, 1, 0}; // Mix stays zero.
    p.save(file);
    const auto text = bytes(file);
    CHECK(schemaVersion(text) == 9);
    const auto doc = nlohmann::json::parse(text);
    CHECK(doc.at("mixer").at("tracks")[0].at("crunch") == nlohmann::json::array({2, 4, 17, -9, 11, 0, 63}));
    CHECK(doc.at("mixer").at("tracks")[1].at("crunch") == nlohmann::json::array({1, 5, 24, 12, -12, 1, 0}));
    CHECK_FALSE(doc.at("mixer").at("tracks")[2].contains("crunch"));
    CHECK_FALSE(doc.at("mixer").at("tracks")[3].contains("crunch"));
    const auto loaded = Project::load(file);
    CHECK(loaded == p);
    CHECK(loaded.tracks[0].crunch == varied);
    CHECK(loaded.tracks[1].crunch.values[6] == 0);
    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    loaded.apply(engine);
    CHECK(Project::capture(engine) == p);
    CHECK(engine.tracks[0].crunch.read() == varied);

    auto changed = p;
    changed.tracks[0].crunch.values[6] = 0;
    CHECK_FALSE(changed == p);
    changed = p;
    changed.tracks[2].crunch.values[2] = 1;
    changed.save(file);
    CHECK(schemaVersion(bytes(file)) == 9);
    CHECK(nlohmann::json::parse(bytes(file)).at("mixer").at("tracks")[2].at("crunch")
          == nlohmann::json::array({0, 2, 1, 0, 0, 1, 0}));
    CHECK(Project::load(file).tracks[2].crunch.values[2] == 1);

    p.tracks[0].crunch = fx::Crunch::Settings{};
    p.tracks[1].crunch = fx::Crunch::Settings{};
    p.tracks[2].crunch = fx::Crunch::Settings{};
    p.save(file);
    CHECK(bytes(file) == clean5);
    CHECK(schemaVersion(bytes(file)) == 5);

    // Valid boundary values save, reopen and validate.
    for (int edge = 0; edge < 2; ++edge) {
        auto bounds = defaultProject();
        for (int k = 0; k < fx::Crunch::count; ++k)
            bounds.tracks[0].crunch.values[size_t(k)] = edge == 0
                ? fx::Crunch::ranges[size_t(k)].low : fx::Crunch::ranges[size_t(k)].high;
        bounds.save(file);
        CHECK(schemaVersion(bytes(file)) == 9);
        CHECK(Project::load(file) == bounds);
    }

    // A schema 9 file with no Crunch keys loads defaults, and a missing key is
    // equivalent to the default array.
    auto defaults = defaultProject();
    auto withCrunch = defaults;
    withCrunch.tracks[3].crunch = varied;
    withCrunch.save(file);
    auto stripped = nlohmann::json::parse(bytes(file));
    stripped["mixer"]["tracks"][3].erase("crunch");
    {
        std::ofstream out(file, std::ios::binary | std::ios::trunc);
        out << stripped.dump();
    }
    const auto loadedDefault = Project::load(file);
    CHECK(loadedDefault == defaults);
    CHECK(loadedDefault.tracks[3].crunch == fx::Crunch::Settings{});
    auto invalid = withCrunch;
    invalid.tracks[3].crunch.values[2] = 25;
    CHECK_THROWS(invalid.save(file));
    CHECK_THROWS(invalid.apply(engine));
    invalid = withCrunch;
    invalid.tracks[3].crunch.values[1] = -1;
    CHECK_THROWS(invalid.save(file));

    // Recovery keeps Crunch settings.
    auto recovery = std::make_unique<Engine>();
    withCrunch.apply(*recovery);
    withCrunch.save(folder.dir / "Recovery.fbproj");
    CHECK(loadRecovery(folder.dir) == withCrunch);
}

TEST_CASE("schema 9 rejects malformed Crunch arrays and schemas 1-8 ignore stray crunch keys") {
    Folder folder;
    auto file = folder.dir / "bad-crunch.fbproj";
    auto p = defaultProject();
    p.tracks[0].crunch.values = {2, 4, 17, -9, 11, 0, 63};
    p.save(file);
    const auto base = bytes(file);
    REQUIRE(schemaVersion(base) == 9);
    const auto doc = nlohmann::json::parse(base);
    const char* sizeMessage = "Wrong number of tracks, patterns, rows or steps.";
    const char* rangeMessage = "Out of range project integer.";
    const char* invalidMessage = "Invalid project parameter.";
    auto reject = [&](const nlohmann::json& bad, const char* message) {
        {
            std::ofstream out(file, std::ios::binary | std::ios::trunc);
            out << bad.dump();
        }
        try {
            (void)Project::load(file);
            FAIL("expected Crunch rejection: " << message);
        } catch (const std::exception& error) {
            CHECK(std::string(error.what()) == message);
        }
    };
    for (const auto& value : {nlohmann::json(-1), nlohmann::json(3), nlohmann::json("0"),
                              nlohmann::json(true), nlohmann::json(nullptr), nlohmann::json(1.5)}) {
        auto bad = doc;
        bad["mixer"]["tracks"][0]["crunch"][0] = value;
        const bool high = value.is_number_integer() && value.get<int>() == 3;
        reject(bad, high ? rangeMessage : invalidMessage);
    }
    for (const auto& value : {nlohmann::json(-13), nlohmann::json(13)}) {
        auto bad = doc;
        bad["mixer"]["tracks"][0]["crunch"][3] = value;
        reject(bad, value.get<int>() < 0 ? invalidMessage : rangeMessage);
        bad = doc;
        bad["mixer"]["tracks"][0]["crunch"][4] = value;
        reject(bad, value.get<int>() < 0 ? invalidMessage : rangeMessage);
    }
    for (const auto& value : {nlohmann::json(-1), nlohmann::json(25)}) {
        auto bad = doc;
        bad["mixer"]["tracks"][0]["crunch"][2] = value;
        reject(bad, value.get<int>() < 0 ? invalidMessage : rangeMessage);
    }
    for (const auto& value : {nlohmann::json(-1), nlohmann::json(6)}) {
        auto bad = doc;
        bad["mixer"]["tracks"][0]["crunch"][1] = value;
        reject(bad, value.get<int>() < 0 ? invalidMessage : rangeMessage);
    }
    for (const auto& value : {nlohmann::json(-1), nlohmann::json(2)}) {
        auto bad = doc;
        bad["mixer"]["tracks"][0]["crunch"][5] = value;
        reject(bad, value.get<int>() < 0 ? invalidMessage : rangeMessage);
    }
    for (const auto& value : {nlohmann::json(-1), nlohmann::json(101)}) {
        auto bad = doc;
        bad["mixer"]["tracks"][0]["crunch"][6] = value;
        reject(bad, value.get<int>() < 0 ? invalidMessage : rangeMessage);
    }
    for (size_t size : {size_t(0), size_t(6), size_t(8)}) {
        auto bad = doc;
        auto& array = bad["mixer"]["tracks"][0]["crunch"];
        while (array.size() > size) array.erase(array.size() - 1);
        while (array.size() < size) array.push_back(0);
        reject(bad, sizeMessage);
    }
    for (const auto& value : {nlohmann::json("crunch"), nlohmann::json(7), nlohmann::json(nullptr)}) {
        auto bad = doc;
        bad["mixer"]["tracks"][0]["crunch"] = value;
        reject(bad, sizeMessage);
    }
    auto missingTrack = doc;
    missingTrack["mixer"]["tracks"][1]["crunch"] = "ignored"; // Still schema 9: rejects it.
    reject(missingTrack, sizeMessage);

    // A valid boundary array loads where each rejected sibling does not.
    auto boundary = doc;
    boundary["mixer"]["tracks"][0]["crunch"] = nlohmann::json::array({2, 5, 24, 12, -12, 1, 100});
    {
        std::ofstream out(file, std::ios::binary | std::ios::trunc);
        out << boundary.dump();
    }
    const auto loadedBoundary = Project::load(file);
    CHECK(loadedBoundary.tracks[0].crunch.values == (std::array<int, 7>{2, 5, 24, 12, -12, 1, 100}));

    fs::create_directory(folder.dir / "FreeBirth Samples");
    fs::copy(fixturePath("FreeBirth Samples"), folder.dir / "FreeBirth Samples",
             fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    const char* fixtures[]{"schema1.fbproj", "schema2.fbproj", "schema3.fbproj", "schema4.fbproj",
                           "schema5.fbproj", "schema6.fbproj", "schema7.fbproj", "schema8.fbproj"};
    for (const auto* name : fixtures) {
        CAPTURE(std::string(name));
        const auto original = Project::load(fixturePath(name));
        auto legacy = nlohmann::json::parse(bytes(fixturePath(name)));
        for (auto& track : legacy["mixer"]["tracks"]) {
            track["crunch"] = nlohmann::json::array({99, "ignored", true});
        }
        {
            std::ofstream out(file, std::ios::binary | std::ios::trunc);
            out << legacy.dump();
        }
        const auto loaded = Project::load(file);
        CHECK(loaded == original);
        CHECK(loaded.tracks[0].crunch == fx::Crunch::Settings{});
    }
    // Even a syntactically valid crunch array is a later-version key in
    // schema 8 and must be ignored, not applied to the project.
    const auto schema8Original = Project::load(fixturePath("schema8.fbproj"));
    auto validKey = nlohmann::json::parse(bytes(fixturePath("schema8.fbproj")));
    validKey["mixer"]["tracks"][0]["crunch"] = nlohmann::json::array({2, 5, 24, 12, -12, 0, 100});
    {
        std::ofstream out(file, std::ios::binary | std::ios::trunc);
        out << validKey.dump();
    }
    const auto loadedValidKey = Project::load(file);
    CHECK(loadedValidKey == schema8Original);
    CHECK(loadedValidKey.tracks[0].crunch == fx::Crunch::Settings{});
}

TEST_CASE("schema 9 round trips chip voice settings and selects schema 9 only when non-default") {
    Folder folder;
    auto file = folder.dir / "chip.fbproj";
    auto p = defaultProject();
    p.save(file);
    const auto clean5 = bytes(file);
    REQUIRE(schemaVersion(clean5) == 5);
    CHECK(clean5.find("\"chip\"") == std::string::npos);

    p.chips[0].values = {1, 5, 1, 1, 73, 4, 3, 1};
    p.chips[1].values = {0, 0, 0, 0, 0, 0, 1, 0};
    p.save(file);
    const auto text = bytes(file);
    CHECK(schemaVersion(text) == 9);
    const auto doc = nlohmann::json::parse(text);
    REQUIRE(doc.at("instruments").contains("chip"));
    CHECK(doc.at("instruments").at("chip")
          == nlohmann::json::array({nlohmann::json::array({1, 5, 1, 1, 73, 4, 3, 1}),
                                    nlohmann::json::array({0, 0, 0, 0, 0, 0, 1, 0})}));
    for (const auto& track : doc.at("mixer").at("tracks"))
        CHECK_FALSE(track.contains("crunch"));
    const auto loaded = Project::load(file);
    CHECK(loaded == p);
    CHECK(loaded.chips[0].values[chip::wave] == 5);
    CHECK(loaded.chips[1].values[chip::filter] == 0);

    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    loaded.apply(engine);
    CHECK(engine.bass[0].chip.read() == p.chips[0]);
    CHECK(engine.bass[1].chip.read() == p.chips[1]);
    CHECK(Project::capture(engine) == p);
    CHECK_FALSE(engine.bass[0].chip.read() == chip::Settings{});

    // New resets the chip voice controls through the blank project.
    auto blank = defaultProject();
    blank.apply(engine);
    CHECK(engine.bass[0].chip.read() == chip::Settings{});
    CHECK(engine.bass[1].chip.read() == chip::Settings{});
    CHECK(Project::capture(engine) == blank);

    // Only non-default chip settings select schema 9; Crunch-only projects keep
    // the E1 bytes and no chip key.
    auto crunchOnly = defaultProject();
    crunchOnly.tracks[0].crunch.values[0] = 1;
    crunchOnly.save(file);
    const auto crunchText = bytes(file);
    CHECK(schemaVersion(crunchText) == 9);
    const auto crunchDoc = nlohmann::json::parse(crunchText);
    CHECK_FALSE(crunchDoc.at("instruments").contains("chip"));
    auto onlyChip = defaultProject();
    onlyChip.chips[1].values[chip::filter] = 1;
    onlyChip.save(file);
    CHECK(schemaVersion(bytes(file)) == 9);
    CHECK(nlohmann::json::parse(bytes(file)).at("instruments").at("chip")
          == nlohmann::json::array({nlohmann::json::array({0, 0, 0, 1, 0, 0, 1, 0}),
                                    nlohmann::json::array({0, 0, 0, 1, 0, 0, 1, 1})}));

    // Boundary values save, reopen and validate.
    for (int edge = 0; edge < 2; ++edge) {
        auto bounds = defaultProject();
        for (int k = 0; k < chip::count; ++k)
            bounds.chips[0].values[k] = edge == 0 ? chip::ranges[k].low : chip::ranges[k].high;
        bounds.save(file);
        CHECK(schemaVersion(bytes(file)) == 9);
        CHECK(Project::load(file) == bounds);
    }

    // Recovery preserves chip settings.
    loaded.save(folder.dir / "Recovery.fbproj");
    CHECK(loadRecovery(folder.dir) == loaded);
}

TEST_CASE("schema 9 rejects malformed chip arrays and schemas 1-8 ignore stray chip keys") {
    Folder folder;
    auto file = folder.dir / "bad-chip.fbproj";
    auto p = defaultProject();
    p.chips[0].values = {1, 3, 0, 1, 25, 2, 4, 0};
    p.save(file);
    const auto base = bytes(file);
    REQUIRE(schemaVersion(base) == 9);
    const auto doc = nlohmann::json::parse(base);
    auto reject = [&](const nlohmann::json& bad, const char* message) {
        {
            std::ofstream out(file, std::ios::binary | std::ios::trunc);
            out << bad.dump();
        }
        try {
            (void)Project::load(file);
            FAIL("expected chip rejection: " << message);
        } catch (const std::exception& error) {
            CHECK(std::string(error.what()) == message);
        }
    };
    const char* sizeMessage = "Wrong number of tracks, patterns, rows or steps.";
    const char* rangeMessage = "Out of range project integer.";
    const char* invalidMessage = "Invalid project parameter.";

    for (const auto& wrong : {nlohmann::json::object(), nlohmann::json("chip"),
                              nlohmann::json(7), nlohmann::json(nullptr), nlohmann::json(true)}) {
        auto bad = doc;
        bad["instruments"]["chip"] = wrong;
        reject(bad, sizeMessage);
    }
    for (size_t size : {size_t(0), size_t(1), size_t(3)}) {
        auto bad = doc;
        auto& chipArray = bad["instruments"]["chip"];
        while (chipArray.size() > size) chipArray.erase(chipArray.size() - 1);
        while (chipArray.size() < size) chipArray.push_back(chipArray[0]);
        reject(bad, sizeMessage);
    }
    for (int synth = 0; synth < 2; ++synth)
        for (size_t size : {size_t(0), size_t(7), size_t(9)}) {
            auto bad = doc;
            auto& row = bad["instruments"]["chip"][synth];
            while (row.size() > size) row.erase(row.size() - 1);
            while (row.size() < size) row.push_back(0);
            reject(bad, sizeMessage);
        }
    for (int k = 0; k < chip::count; ++k) {
        auto high = doc;
        high["instruments"]["chip"][0][k] = chip::ranges[k].high + 1;
        reject(high, rangeMessage);
        auto low = doc;
        low["instruments"]["chip"][1][k] = chip::ranges[k].low - 1;
        reject(low, invalidMessage);
    }
    for (const auto& wrong : {nlohmann::json("0"), nlohmann::json(false),
                              nlohmann::json(nullptr), nlohmann::json(1.5)}) {
        auto bad = doc;
        bad["instruments"]["chip"][0][1] = wrong;
        reject(bad, invalidMessage);
        bad = doc;
        bad["instruments"]["chip"][1][4] = wrong;
        reject(bad, invalidMessage);
    }

    // Valid array boundaries load where a rejected sibling does not.
    auto boundary = doc;
    boundary["instruments"]["chip"][0] = nlohmann::json::array({1, 7, 1, 1, 100, 6, 6, 1});
    {
        std::ofstream out(file, std::ios::binary | std::ios::trunc);
        out << boundary.dump();
    }
    const auto loadedBoundary = Project::load(file);
    CHECK(loadedBoundary.chips[0].values == (std::array<int, chip::count>{1, 7, 1, 1, 100, 6, 6, 1}));

    fs::create_directory(folder.dir / "FreeBirth Samples");
    fs::copy(fixturePath("FreeBirth Samples"), folder.dir / "FreeBirth Samples",
             fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    const char* fixtures[]{"schema1.fbproj", "schema2.fbproj", "schema3.fbproj", "schema4.fbproj",
                           "schema5.fbproj", "schema6.fbproj", "schema7.fbproj", "schema8.fbproj"};
    for (const auto* name : fixtures) {
        CAPTURE(std::string(name));
        const auto original = Project::load(fixturePath(name));
        auto legacy = nlohmann::json::parse(bytes(fixturePath(name)));
        legacy["instruments"]["chip"] = nlohmann::json::array(
            {nlohmann::json::array({99, "ignored", true, -5, 1000, 9, 0, 7}),
             nlohmann::json::value_t::null});
        {
            std::ofstream out(file, std::ios::binary | std::ios::trunc);
            out << legacy.dump();
        }
        const auto loaded = Project::load(file);
        CHECK(loaded == original);
        CHECK(loaded.chips[0] == chip::Settings{});
        CHECK(loaded.chips[1] == chip::Settings{});
    }
    const auto schema8Original = Project::load(fixturePath("schema8.fbproj"));
    auto validKey = nlohmann::json::parse(bytes(fixturePath("schema8.fbproj")));
    validKey["instruments"]["chip"] = nlohmann::json::array(
        {nlohmann::json::array({1, 5, 1, 1, 75, 4, 3, 1}),
         nlohmann::json::array({1, 7, 1, 1, 100, 6, 6, 1})});
    {
        std::ofstream out(file, std::ios::binary | std::ios::trunc);
        out << validKey.dump();
    }
    const auto loadedValidKey = Project::load(file);
    CHECK(loadedValidKey == schema8Original);
    CHECK(loadedValidKey.chips[0] == chip::Settings{});
    CHECK(loadedValidKey.chips[1] == chip::Settings{});

    // Schema 9 with the chip key missing defaults; malformed validation still
    // refuses to save or apply out-of-range controls.
    auto missing = nlohmann::json::parse(base);
    missing["instruments"].erase("chip");
    {
        std::ofstream out(file, std::ios::binary | std::ios::trunc);
        out << missing.dump();
    }
    const auto defaults = Project::load(file);
    CHECK(defaults.chips[0] == chip::Settings{});
    CHECK(defaults.chips[1] == chip::Settings{});
    auto invalid = p;
    invalid.chips[0].values[chip::wave] = 8;
    CHECK_THROWS(invalid.save(file));
    auto engineStorage = std::make_unique<Engine>();
    CHECK_THROWS(invalid.apply(*engineStorage));
    CHECK(defaults == Project::load(file));
}

TEST_CASE("Songs saved under the earlier product name keep their samples") {
    Folder folder;
    const auto old = folder.dir / "FreeBirth Samples", now = folder.dir / "Natterjack Samples";
    fs::copy(fixturePath("FreeBirth Samples"), old, fs::copy_options::recursive);
    const auto count = [](const fs::path& dir) {
        return std::distance(fs::directory_iterator(dir), fs::directory_iterator{});
    };
    const auto before = count(old);
    const auto file = folder.dir / "song.fbproj";
    fs::copy_file(fixturePath("schema8.fbproj"), file);
    const auto song = Project::load(file);
    size_t assigned = 0;
    for (const auto& rows : song.samples)
        for (const auto& s : rows) assigned += s.assigned();
    REQUIRE(assigned > 0);
    CHECK_FALSE(song.missing());

    // Saving collects into the new folder and leaves the old one alone.
    song.save(file);
    CHECK(count(now) > 0);
    CHECK(count(old) == before);
    fs::remove_all(old);
    CHECK(Project::load(file) == song);
    CHECK_FALSE(Project::load(file).missing());

    // A damaged new copy does not hide an intact old one.
    fs::rename(now, old);
    fs::create_directory(now);
    for (const auto& entry : fs::directory_iterator(old))
        std::ofstream(now / entry.path().filename()) << "damaged";
    CHECK_FALSE(Project::load(file).missing());
}
