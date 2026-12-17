#include "sequencer/Roll.h"
#include <memory>
#include "sequencer/Arrangement.h"
#include "sequencer/PatternEditor.h"
#include "sequencer/Session.h"
#include "export/Wave.h"
#include "midi/SequenceFile.h"
#include <doctest/doctest.h>
#include <fstream>
#include <random>
#include <thread>

using namespace fb;

TEST_CASE("drawing, sizing and cropping a tied acid note across a page") {
    Roll r;
    r.length = 64;
    CHECK_FALSE(r.draw(-1,36));
    CHECK_FALSE(r.draw(0,23));
    REQUIRE(r.draw(15,42));
    r.steps[15].slide = true;
    r.steps[15].lockA = 70;
    r.steps[15].shift = -8;
    r.steps[15].protect = true;
    REQUIRE(r.resize(15,19,42));
    CHECK(r.tail(15) == 19);
    CHECK(r.head(17) == 15);
    CHECK(r.steps[19].slide);
    CHECK(r.steps[19].lockA == 70);
    CHECK(r.steps[19].shift == -8);
    CHECK(r.steps[19].protect);
    CHECK(r.steps[19].gate == 42);
    r.select(18);
    CHECK(r.selected.count() == 5);
    r.change(Roll::Field::gate,55);
    r.change(Roll::Field::hits,4);
    CHECK(r.steps[15].ratchets == 4);
    CHECK(r.steps[15].gate == 100);
    CHECK(r.steps[19].ratchets == 1);
    CHECK(r.steps[19].gate == 55);
    REQUIRE(r.resize(18,16,75));
    CHECK_FALSE(r.on(17));
    CHECK(r.steps[16].slide);
    REQUIRE(r.move(1,-2));
    CHECK(r.steps[16].lockA == 70);
    CHECK(r.steps[16].note == 40);
    CHECK(r.tail(16) == 17);
    r.toggle(true);
    CHECK_FALSE(r.steps[17].slide);
    CHECK(r.steps[16].slide);
    r.erase();
    CHECK(r.steps == Pattern::Steps{});
}

TEST_CASE("sparse moves, transposition and paste are all or nothing") {
    Roll r;
    REQUIRE(r.draw(0,24));
    REQUIRE(r.draw(1,57));
    REQUIRE(r.draw(2,84));
    r.select(0,true);
    const auto saved = r;
    CHECK_FALSE(r.move(1,0));
    CHECK_FALSE(r.move(0,-1));
    CHECK_FALSE(r.move(0,1));
    CHECK_FALSE(r.resize(0,2,100));
    CHECK_FALSE(r.paste(r,14));
    CHECK(r.steps == saved.steps);
    CHECK(r.selected == saved.selected);
    REQUIRE(r.duplicate());
    CHECK(r.steps[3].note == 24);
    CHECK(r.steps[5].note == 84);
    CHECK_FALSE(r.on(4));
    r.range(3,5);
    r.toggle(false);
    r.change(Roll::Field::velocity,122);
    r.change(Roll::Field::chance,77);
    r.change(Roll::Field::shift,-11);
    Roll b;
    REQUIRE(b.paste(r,13));
    CHECK(b.steps[15].accent);
    CHECK(b.steps[13].velocity == 122);
    CHECK(b.steps[15].shift == -11);
    CHECK(b.steps[13].probability == 77);
    REQUIRE(r.move(6,0));
    CHECK(r.steps[1] == saved.steps[1]);
    CHECK_FALSE(r.on(3));
}

TEST_CASE("all scale roots snap within the keyboard and resolve ties downward") {
    CHECK(Roll::nearest(37,0,Roll::Scale::major) == 36);
    CHECK(Roll::nearest(39,0,Roll::Scale::minor) == 39);
    for (int root = 0; root < 12; ++root)
        for (auto scale : {Roll::Scale::chromatic,Roll::Scale::major,Roll::Scale::minor,
                           Roll::Scale::dorian,Roll::Scale::pentatonic})
            for (int i = 24; i <= 84; ++i) {
                int n = Roll::nearest(i,root,scale);
                REQUIRE(n >= 24);
                REQUIRE(n <= 84);
                REQUIRE(Roll::inScale(n,root,scale));
            }
}

TEST_CASE("one phrase edit shares step history while leaving hidden steps and other banks alone") {
    Pattern pattern;
    PatternEditor editor(pattern);
    pattern.editing = 2;
    pattern.set(63,{58,120,56,true});
    Roll r;
    r.steps = editor.copy();
    REQUIRE(r.draw(1,37));
    REQUIRE(r.resize(1,5,50));
    r.tune(0,Roll::Scale::major);
    CHECK(r.steps[5].note == 36);
    editor.paste(r.steps);
    pattern.editing = 0;
    CHECK_FALSE(editor.canUndo());
    pattern.editing = 2;
    editor.undo();
    CHECK_FALSE(pattern.get(1).enabled);
    CHECK(pattern.get(63).enabled);
    CHECK_FALSE(editor.canUndo());
    editor.redo();
    CHECK(editor.copy() == r.steps);
}

TEST_CASE("scene insertion and reordering preserve captured transitions and history") {
    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    SessionHistory history;
    history.reset(engine);
    Arrangement a{engine.timeline.read(),1};
    a.song.scenes[1].carry = true;
    a.song.scenes[1].clips = {3,2,1,Scene::rest};
    REQUIRE(a.duration(23));
    auto phrase = a.song.scenes[1];
    REQUIRE(a.duplicate());
    CHECK(a.index == 2);
    REQUIRE(a.moveTo(4));
    CHECK(a.song.scenes[4] == phrase);
    CHECK(a.song.steps() == 94);
    const auto full = a.song;
    engine.timeline.apply(full);
    history.record(engine);
    REQUIRE(a.remove());
    CHECK(a.song.scenes[a.song.length] == phrase);
    engine.timeline.apply(a.song);
    history.move(engine,false);
    CHECK(engine.timeline.read() == full);
    history.move(engine,true);
    CHECK(engine.timeline.read() == a.song);
    REQUIRE(a.duration(128));
    CHECK(a.song.scenes[a.index].bars == 8);
    CHECK(a.song.scenes[a.index].duration == 0);
    CHECK_FALSE(a.duration(129));
    CHECK_FALSE(a.duration(0));
    a.song.length = Song::capacity;
    CHECK_FALSE(a.duplicate());
    a.song.length = 1;
    a.index = 0;
    CHECK_FALSE(a.remove());
    CHECK_FALSE(a.moveTo(1));
}

TEST_CASE("arrangement edits work at indices 15, 16 and 63 and at full capacity") {
    auto makeScene = [](int seed) {
        Scene s;
        s.clips = {seed % 16, (seed + 3) % 16, seed % 7 == 0 ? Scene::rest : (seed + 7) % 16, (seed + 11) % 16};
        s.bars = 1 + seed % 8;
        s.duration = seed % 5 == 0 ? 0 : 1 + seed;
        s.carry = seed % 2 == 0;
        return s;
    };
    Song full;
    full.length = Song::capacity;
    for (int i = 0; i < Song::capacity; ++i) full.scenes[i] = makeScene(i);

    {
        auto song = full;
        song.length = 17;
        Arrangement a{song, 15};
        const auto moved = song.scenes[15];
        const auto shifted = song.scenes[16];
        REQUIRE(a.duplicate());
        CHECK(a.song.length == 18);
        CHECK(a.index == 16);
        CHECK(a.song.scenes[15] == moved);
        CHECK(a.song.scenes[16] == moved);
        CHECK(a.song.scenes[17] == shifted);
    }
    for (int index : {15, 16, 63}) {
        Arrangement fullAt{full, index};
        CHECK_FALSE(fullAt.duplicate());

        Arrangement removeAt{full, index};
        const auto removed = full.scenes[index];
        const auto shifted = index < 63 ? full.scenes[index + 1] : full.scenes[63];
        REQUIRE(removeAt.remove());
        CHECK(removeAt.song.length == 63);
        CHECK(removeAt.index == std::min(index, 62));
        CHECK(removeAt.song.scenes[63] == removed);
        if (index < 63) {
            CHECK(removeAt.song.scenes[index] == shifted);
            CHECK(removeAt.song.scenes[62] == full.scenes[63]);
        }
    }
    {
        Arrangement a{full, 15};
        REQUIRE(a.moveTo(16));
        CHECK(a.index == 16);
        CHECK(a.song.scenes[15] == full.scenes[16]);
        CHECK(a.song.scenes[16] == full.scenes[15]);
        REQUIRE(a.moveTo(63));
        CHECK(a.index == 63);
        CHECK(a.song.scenes[63] == full.scenes[15]);
        REQUIRE(a.moveTo(16));
        CHECK(a.index == 16);
        CHECK(a.song.scenes[16] == full.scenes[15]);
    }
    for (int index : {15, 16, 63}) {
        Arrangement a{full, index};
        REQUIRE(a.duration(23));
        CHECK(a.song.scenes[index].duration == 23);
        CHECK(a.song.scenes[index].bars == 2);
        REQUIRE(a.duration(128));
        CHECK(a.song.scenes[index].duration == 0);
        CHECK(a.song.scenes[index].bars == 8);
        REQUIRE(a.duration(1));
        CHECK(a.song.scenes[index].duration == 1);
        CHECK(a.song.scenes[index].bars == 1);
        CHECK_FALSE(a.duration(0));
        CHECK_FALSE(a.duration(129));
    }
    {
        Song song = full;
        const auto parked = song.scenes[18];
        song.length = 10;
        CHECK(song.scenes[18] == parked);
        song.length = 20;
        CHECK(song.scenes[18] == parked);
    }
}

TEST_CASE("concurrent scene replacement cannot play the hidden clip of a shortened song") {
    Timeline t;
    Song shortSong;
    shortSong.length = 1;
    shortSong.enabled = true;
    shortSong.scenes[0].duration = 1;
    auto longSong = shortSong;
    longSong.length = 2;
    longSong.scenes[1].duration = 1;
    shortSong.scenes[1].clips[0] = 3;
    t.apply(longSong);
    t.advance(true);
    std::thread writer([&] {
        for (int i = 0; i < 5000; ++i) t.apply(i%2 ? longSong : shortSong);
    });
    int wrong = 0;
    for (int i = 0; i < 20000; ++i) {
        t.advance(false);
        if (t.clip(0,0) != 0) ++wrong;
    }
    writer.join();
    CHECK(wrong == 0);
}

TEST_CASE("a roll phrase and fractional scene survive save, reopen, WAV and MIDI export") {
    namespace fs = std::filesystem;
    struct Folder {
        fs::path dir = fs::temp_directory_path() / ("roll-" + std::to_string(std::random_device{}()));
        ~Folder() { std::error_code ec; fs::remove_all(dir,ec); }
    } tmp;
    REQUIRE(fs::create_directory(tmp.dir));
    auto eStorage = std::make_unique<Engine>();
    Engine& e = *eStorage;
    Roll r;
    REQUIRE(r.draw(1,47));
    REQUIRE(r.resize(1,4,43));
    REQUIRE(r.duplicate());
    PatternEditor(e.bass[0].pattern).paste(r.steps);
    Arrangement a{e.timeline.read(),0};
    a.song.enabled = true;
    a.song.length = 1;
    REQUIRE(a.duration(13));
    e.timeline.apply(a.song);
    auto p = Project::capture(e);
    p.save(tmp.dir/"roll.fbproj");
    const auto loaded = Project::load(tmp.dir/"roll.fbproj");
    REQUIRE(loaded == p);
    const Wave render{48000,24,1};
    REQUIRE(render.render(p,tmp.dir/"a.wav"));
    REQUIRE(render.render(loaded,tmp.dir/"b.wav"));
    midi::exportSequence(tmp.dir/"a.mid",p,1);
    midi::exportSequence(tmp.dir/"b.mid",loaded,1);
    auto bytes = [&](const char* name) {
        std::ifstream in(tmp.dir/name,std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), {});
    };
    CHECK(bytes("a.wav").size() > 10000);
    CHECK(bytes("a.wav") == bytes("b.wav"));
    CHECK(bytes("a.mid").size() > 50);
    CHECK(bytes("a.mid") == bytes("b.mid"));

    // One long swung sixteenth at 75% ends at tick 3600 (VLQ 9c 10).
    p.swing = 75;
    p.song.scenes[0].duration = 1;
    p.tracks[0].banks[0].lanes[0][0] = {48,100,100,true};
    midi::exportSequence(tmp.dir/"odd.mid",p,1);
    const auto odd = bytes("odd.mid");
    CHECK(odd.find("\x9c\x10\xff\x2f\x00",0,5) != std::string::npos);
    CHECK(odd.find("\x9c\x10\x80\x30\x00\x00\xff\x2f\x00",0,9) != std::string::npos);
}
