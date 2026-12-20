#include "midi/SequenceFile.h"
#include <memory>
#include "sequencer/NoteBank.h"
#include "export/Wave.h"
#include <doctest/doctest.h>
#include <fstream>
#include <random>

using namespace fb;

namespace {
struct Folder {
    std::filesystem::path dir = std::filesystem::temp_directory_path() /
        ("natterjack-notes-" + std::to_string(std::random_device{}()));
    Folder() { REQUIRE(std::filesystem::create_directory(dir)); }
    ~Folder() { std::error_code ec; std::filesystem::remove_all(dir, ec); }
};

std::string bytes(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
}

TEST_CASE("two producers schedule timestamped notes at exact offsets and safely recover on overflow") {
    midi::Player p;
    p.prepare(48000);
    p.select(0);
    p.inputChannel.store(3);
    p.block(100000, 512);
    p.post(58, 95, 101000, 1);
    p.post(58, 95, 101500, 3);
    p.post(64, 75, 102000);
    p.post(64, 0, 110500);
    p.block(110000, 512);
    CHECK(p.due[0] == 96);
    CHECK(p.due[1] == 72);
    CHECK(p.next[1].source == 3);
    p.pop(0);
    CHECK(p.due[0] == 512);
    p.block(120000, 137);
    CHECK(p.due[0] == 24);
    p.cancel();
    for (int i = 0; i < 129; ++i) p.post(55, 80, 120000);
    CHECK(p.overflow.load());
    CHECK(p.block(121000, 17));
    CHECK(p.due[0] == 17);
    p.post(72, 81, 121000);
    p.block(122000, 48);
    CHECK(p.due[0] == 0);
    CHECK(p.next[0].note == 72);
}

TEST_CASE("audition leaves transport stopped, ignores unrelated releases and panic silences held notes") {
    auto eStorage = std::make_unique<Engine>();
    Engine& e = *eStorage;
    e.prepare(48000);
    e.player.select(1);
    e.render(nullptr, 0, 200, -1, 100000);
    e.player.post(62, 127, 102000, 1);
    std::array<float, 480> out{};
    float* channel = out.data();
    e.render(&channel, 1, 480, -1, 110000);
    CHECK(std::all_of(out.begin(), out.begin() + 96, [](float x) { return x == 0; }));
    CHECK(e.takePeak() > 0.001f);
    CHECK_FALSE(e.playing());
    CHECK(e.player.heldNote.load() == 62);
    e.player.post(62, 0, 110000, 2);
    e.render(nullptr, 0, 17, -1, 111000);
    CHECK(e.player.heldNote.load() == 62);
    e.player.select(2);
    e.render(nullptr, 0, 480);
    CHECK(e.player.heldNote.load() == -1);
    e.player.post(36, 110, 0, 10);
    e.render(nullptr, 0, 480);
    CHECK(e.kits[0].active(drums::kick));
    e.stop();
    e.render(nullptr, 0, 480);
    e.render(&channel, 1, 480);
    CHECK(std::all_of(out.begin(), out.end(), [](float x) { return x == 0; }));
}

TEST_CASE("capture follows swung track time at every resolution across uneven block sizes") {
    for (int rate : {44100, 48000, 96000}) {
        for (int resolution = 0; resolution < 4; ++resolution) {
            CAPTURE(rate);
            CAPTURE(resolution);
            auto eStorage = std::make_unique<Engine>();
            Engine& e = *eStorage;
            e.prepare(rate);
            e.player.select(0);
            e.swing.store(65);
            e.player.quantize.store(0);
            e.tracks[0].resolution.store(resolution);
            e.tracks[0].setLength(5);
            NoteBank bank(e);
            REQUIRE(bank.begin(0, false, false));
            // Edge 8 plus 6.5% of a straight step is 5% of the next swung step.
            const int when = rate + (rate * 65 + 7999) / 8000;
            for (int pos = 0; pos < when;) {
                int n = std::min(when - pos, 31 + pos % 477);
                e.render(nullptr, 0, n);
                pos += n;
            }
            e.player.post(54, 91, 0, 3);
            e.render(nullptr, 0, 91);
            e.player.post(54, 0, 0, 3);
            e.render(nullptr, 0, 21);
            bank.finish();
            const int index = (8 * Clock::ticks / Groove::period(resolution)) % 5;
            auto hit = e.bass[0].pattern.get(index);
            REQUIRE(hit.enabled);
            CHECK(hit.note == 54);
            CHECK(hit.velocity == 91);
            CHECK(std::abs(hit.shift - 5.0 * Clock::ticks / Groove::period(resolution)) <= 0.51);
        }
    }
}

TEST_CASE("count in spans one bar, excludes notes and click from the saved project and captures ties") {
    auto eStorage = std::make_unique<Engine>();
    Engine& e = *eStorage;
    e.prepare(8000);
    e.player.select(0);
    NoteBank bank(e);
    const auto original = Project::capture(e);
    REQUIRE(bank.begin(0, false, true));
    e.render(nullptr, 0, 1000);
    CHECK(e.player.counting.load() == 4);
    CHECK(e.takePeak() > 0);
    e.player.post(64, 90, 0);
    e.render(nullptr, 0, 1000);
    e.player.post(64, 0, 0);
    e.render(nullptr, 0, 14000);
    bank.poll();
    CHECK(Project::capture(e) == original);
    e.player.post(51, 79, 0);
    e.render(nullptr, 0, 2500);
    CHECK(e.player.counting.load() == 0);
    e.player.post(51, 0, 0);
    e.render(nullptr, 0, 1);
    bank.finish();
    auto& p = e.bass[0].pattern;
    CHECK(p.get(0).slide);
    CHECK(p.get(1).slide);
    CHECK_FALSE(p.get(2).slide);
    CHECK(p.get(2).gate == 50);
    CHECK_FALSE(p.get(3).enabled);
    Folder f;
    auto captured = Project::capture(e);
    auto file = f.dir / "keys.fbproj";
    captured.save(file);
    auto loaded = Project::load(file);
    CHECK(loaded == captured);
    Wave wave{48000, 24, 1};
    REQUIRE(wave.render(loaded, f.dir / "disk.wav"));
    REQUIRE(wave.render(captured, f.dir / "memory.wav"));
    CHECK(bytes(f.dir / "disk.wav") == bytes(f.dir / "memory.wav"));
}

TEST_CASE("replace and overdub record independent drum rows and undo the whole pass safely") {
    auto eStorage = std::make_unique<Engine>();
    Engine& e = *eStorage;
    e.prepare(8000);
    e.player.select(2);
    e.selectSlot(2, 1);
    NoteBank b(e);
    const auto initial = b.snapshot(2, 1);
    REQUIRE(b.begin(2, false, false));
    e.player.post(36, 110, 0, 10);
    e.player.post(38, 71, 0, 10);
    e.render(nullptr, 0, 1000);
    b.poll();
    const auto pass = b.snapshot(2, 1);
    CHECK(pass.lanes[0][0].velocity == 110);
    CHECK(pass.lanes[1][0].velocity == 71);
    b.finish();
    REQUIRE(b.begin(2, true, true));
    e.player.post(42, 105, 0, 10);
    e.render(nullptr, 0, 91);
    e.stop();
    b.finish();
    auto layered = b.snapshot(2, 1);
    CHECK(layered.lanes[0][0].velocity == 110);
    CHECK(layered.lanes[drums::closed][1].velocity == 105);
    CHECK(b.move(false) == 2);
    CHECK(b.snapshot(2, 1) == pass);
    CHECK(b.move(false) == 2);
    CHECK(b.snapshot(2, 1) == initial);
    CHECK(b.move(true) == 2);
    CHECK(b.move(true) == 2);
    CHECK(b.snapshot(2, 1) == layered);
    e.kits[0].lanes[0].pattern.set(0, {});
    CHECK(b.move(false) == -2);
    e.midiIn.arm(true);
    CHECK_FALSE(b.begin(2, true, true));
}

TEST_CASE("MIDI song export keeps channel assignments, carry, partial scenes, swing and bar offsets") {
    Folder folder;
    auto file = folder.dir / "arrangement.mid";
    auto eStorage = std::make_unique<Engine>();
    Engine& e = *eStorage;
    auto p = Project::capture(e);
    for (auto& t : p.tracks)
        for (auto& b : t.banks) for (auto& lane : b.lanes) lane = {};
    p.swing = 63;
    p.song.enabled = true;
    p.song.length = 3;
    p.song.scenes[0] = {{0, Scene::rest, 0, Scene::rest}, 1, 5};
    p.song.scenes[1] = {{0, Scene::rest, 0, Scene::rest}, 1, 11, true};
    p.song.scenes[2] = {{1, 0, Scene::rest, 0}, 1, 8};
    p.tracks[0].banks[0].lanes[0][7] = {53, 96, 42, true};
    p.tracks[0].banks[0].lanes[0][7].shift = -7;
    p.tracks[0].banks[1].lanes[0][0] = {66, 104, 100, true, false, true};
    p.tracks[0].banks[1].lanes[0][1] = {66, 104, 48, true};
    p.tracks[1].banks[0].lanes[0][0] = {70, 107, 62, true};
    p.tracks[2].banks[0].lanes[drums::snare][4] = {36, 77, 60, true};
    p.tracks[3].banks[0].lanes[drums::open][3] = {36, 115, 60, true};
    midi::exportSequence(file, p, 4);
    auto part = [&](int t, int bar) {
        return midi::importPart(file, t, midi::channels[t], bar, 16, 0, 63, 0).bank;
    };
    CHECK(part(0, 1).lanes[0][7] == p.tracks[0].banks[0].lanes[0][7]);
    CHECK(part(0, 2).lanes[0][0].note == 66);
    CHECK(part(0, 2).lanes[0][0].slide);
    CHECK(part(0, 2).lanes[0][1].gate == 48);
    CHECK(part(1, 2).lanes[0][0].note == 70);
    CHECK(part(2, 1).lanes[drums::snare][4].velocity == 77);
    CHECK(part(3, 2).lanes[drums::open][3].velocity == 115);
    CHECK_THROWS(part(3, 1));
    CHECK_THROWS(part(0, 3));
    auto data = bytes(file);
    for (size_t size = 0; size < data.size(); ++size) {
        std::ofstream(file, std::ios::binary).write(data.data(), std::streamsize(size));
        CHECK_THROWS(part(0, 1));
    }
}

TEST_CASE("MIDI export uses pattern slots above three in pattern and carried song mode") {
    Folder folder;
    auto file = folder.dir / "pages.mid";
    auto eStorage = std::make_unique<Engine>();
    Engine& e = *eStorage;
    auto p = Project::capture(e);
    for (auto& t : p.tracks)
        for (auto& bank : t.banks)
            for (auto& lane : bank.lanes) lane = {};
    p.tracks[0].banks[5].lanes[0][0] = {60, 110, 80, true};
    p.tracks[0].selected = 5;
    midi::exportSequence(file, p, 1);
    auto pattern = midi::importPart(file, 0, midi::channels[0], 1, 16, 0, 50, 0).bank;
    CHECK(pattern.lanes[0][0].note == 60);
    p.tracks[0].banks[15].lanes[0][0] = {72, 105, 80, true};
    p.tracks[0].banks[4].lanes[0][0] = {65, 100, 80, true};
    p.song.enabled = true;
    p.song.length = 3;
    p.song.scenes[0] = {{15, Scene::rest, 0, 0}, 1, 8, false};
    p.song.scenes[1] = {{15, Scene::rest, 0, 0}, 1, 8, true};
    p.song.scenes[2] = {{4, Scene::rest, 0, 0}, 1, 8, false};
    midi::exportSequence(file, p, 1);
    CHECK(midi::importPart(file, 0, midi::channels[0], 1, 16, 0, 50, 0).bank.lanes[0][0].note == 72);
    CHECK(midi::importPart(file, 0, midi::channels[0], 2, 16, 0, 50, 0).bank.lanes[0][0].note == 65);
}

TEST_CASE("format zero MIDI accepts running status and rejects overlong deltas and SMPTE") {
    Folder folder;
    auto file = folder.dir / "clip.mid";
    std::vector<unsigned char> data{'M','T','h','d',0,0,0,6,0,0,0,1,0,96,'M','T','r','k',0,0,0,17,
        0,144,60,107,12,60,0,12,62,77,24,62,0,0,255,47,0};
    auto read = [&] {
        std::ofstream(file, std::ios::binary).write(reinterpret_cast<const char*>(data.data()), data.size());
        return midi::importPart(file, 0, 1, 1, 16, 0, 50, 100);
    };
    auto part = read();
    CHECK(part.hits == 2);
    CHECK(part.bank.lanes[0][0].gate == 50);
    CHECK(part.bank.lanes[0][1].gate == 100);
    data[12] = 128;
    CHECK_THROWS(read());
    data[12] = 0;
    for (int i = 22; i < 26; ++i) data[i] = 255;
    CHECK_THROWS(read());
}
