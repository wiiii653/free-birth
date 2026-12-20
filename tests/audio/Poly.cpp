#include "export/Wave.h"
#include <memory>
#include "midi/SequenceFile.h"
#include "sequencer/Harmony.h"
#include "sequencer/NoteBank.h"
#include "sequencer/PatternEditor.h"
#include <doctest/doctest.h>
#include <fstream>
#include <random>

using namespace fb;

namespace {
struct Folder {
    std::filesystem::path dir = std::filesystem::temp_directory_path() /
        ("natterjack-poly-" + std::to_string(std::random_device{}()));
    Folder() { REQUIRE(std::filesystem::create_directory(dir)); }
    ~Folder() { std::error_code ec; std::filesystem::remove_all(dir,ec); }
};
std::string bytes(const std::filesystem::path& path) {
    std::ifstream in(path,std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
void playChord(Engine& e) {
    for (int n : {36,40,43,47}) e.player.post(n,96,0,1);
    e.render(nullptr,0,32);
}
}

TEST_CASE("poly audition allocates distinct held voices, steals oldest and ignores stale releases") {
    auto eStorage = std::make_unique<Engine>();
    Engine& e = *eStorage;
    e.bass[1].toggle();
    e.prepare(48000);
    e.player.select(1);
    playChord(e);
    CHECK_FALSE(e.playing());
    for (int r = 0; r < 4; ++r) CHECK(e.player.holding(r));
    e.player.post(40,100,0,1);
    e.player.post(52,100,0,1);
    e.player.post(36,0,0,1);
    e.player.post(52,0,0,2);
    e.render(nullptr,0,513);
    CHECK(e.player.heldNotes[0].load() == 52);
    CHECK(e.player.heldNotes[1].load() == 40);
    e.player.post(43,0,0,1);
    e.render(nullptr,0,127);
    CHECK_FALSE(e.player.holding(2));
    CHECK(e.player.heldNote.load() == 52);
    e.bass[1].toggle();
    e.render(nullptr,0,111);
    for (const auto& note : e.player.heldNotes) CHECK(note.load() == -1);
    e.bass[1].toggle();
    playChord(e);
    e.player.select(0);
    e.render(nullptr,0,45);
    CHECK(e.player.heldNote.load() == -1);
    e.bass[0].toggle();
    playChord(e);
    e.stop();
    e.render(nullptr,0,512);
    for (int i = 0; i < 4; ++i) CHECK_FALSE(e.player.holding(i));
    std::array<float,256> out{};
    auto* channel = out.data();
    e.render(&channel,1,256);
    CHECK(std::all_of(out.begin(),out.end(),[](float v){return v == 0;}));
}

TEST_CASE("recorded voices have independent gates, ties and history across mode switches") {
    auto eStorage = std::make_unique<Engine>();
    Engine& e = *eStorage;
    e.bass[0].toggle();
    e.prepare(8000);
    e.player.select(0);
    NoteBank history(e);
    const auto initial = history.snapshot(0,0);
    REQUIRE(history.begin(0,false,false));
    playChord(e);
    for (int i = 0; i < 4; ++i) {
        e.render(nullptr,0,i ? 999 : 468);
        e.player.post(std::array{36,40,43,47}[i],0,0,1);
        e.render(nullptr,0,1);
        history.poll();
    }
    history.finish();
    const auto take = history.snapshot(0,0);
    REQUIRE(take.lanes.size() == 4);
    for (int r = 0; r < 4; ++r) {
        for (int i = 0; i <= r; ++i) {
            CHECK(take.lanes[r][i].enabled);
            CHECK(take.lanes[r][i].slide == (i < r));
            CHECK(take.lanes[r][i].gate == (i < r ? 100 : 50));
        }
        CHECK_FALSE(take.lanes[r][r+1].enabled);
    }
    e.bass[0].toggle();
    REQUIRE(history.move(false) == 0);
    CHECK(history.snapshot(0,0,4) == initial);
    REQUIRE(history.move(true) == 0);
    CHECK(history.snapshot(0,0,4) == take);
    CHECK_FALSE(history.replace(0,take,false));
    e.bass[0].lane(3).set(1,{});
    CHECK(history.move(false) == -2);
}

TEST_CASE("harmonizing a phrase is one reversible edit with no partial collisions") {
    Poly synth;
    synth.toggle();
    PatternEditor edit(synth);
    edit.clear();
    edit.reset();
    Roll phrase;
    REQUIRE(phrase.draw(0,48));
    phrase.steps[0].shift = -4;
    REQUIRE(phrase.resize(0,2,63));
    edit.pasteVoice(0,phrase.steps);
    const auto before = edit.parts();
    auto parts = before;
    REQUIRE(Harmony::build(parts,phrase,0,7,0) == Harmony::ok);
    edit.pasteParts(parts);
    CHECK(parts[1][1].note == 51);
    CHECK(parts[2][1].note == 55);
    CHECK(parts[3][1].note == 58);
    CHECK(parts[3][1].shift == -4);
    CHECK(parts[3][2].gate == 63);
    edit.undo();
    CHECK(edit.parts() == before);
    edit.redo();
    CHECK(edit.parts() == parts);
    auto collision = before;
    collision[3][2] = {60,112,88,true};
    const auto saved = collision;
    CHECK(Harmony::build(collision,phrase,0,6,0) == Harmony::occupied);
    CHECK(collision == saved);
    parts = before;
    CHECK(Harmony::build(parts,phrase,0,0,1) == Harmony::ok);
    CHECK(parts[1][1].note == 40);
    CHECK(parts[2][1].note == 43);
    REQUIRE(phrase.move(0,35));
    parts = before;
    const auto old = parts;
    CHECK(Harmony::build(parts,phrase,0,0,0) == Harmony::outside);
    CHECK(parts == old);
}

TEST_CASE("four independent voices render the sum of their isolated stems at every block size") {
    auto eStorage = std::make_unique<Engine>();
    Engine& e = *eStorage;
    e.bass[0].toggle();
    e.tracks[0].resolution.store(3);
    e.swing.store(64);
    auto render = [&](int rate,int mask,int block) {
        for (int r = 0; r < 4; ++r) {
            auto& lane = e.bass[0].lane(r);
            lane.loadStarter({});
            if (!(mask & (1<<r))) continue;
            lane.set(0,{36+4*r,102,100,true,true,true});
            Step last{43+3*r,107,65,true,false,false,100,r+1,60+r,35};
            last.shift = 3*r;
            lane.set(1,last);
        }
        e.prepare(rate);
        e.play();
        std::vector<float> out(rate/4);
        for (int at = 0; at < int(out.size()); at += block) {
            float* dst = out.data()+at;
            e.render(&dst,1,std::min(block,int(out.size())-at),0);
        }
        return out;
    };
    for (int rate : {44100,48000,96000}) {
        auto full = render(rate,15,193);
        CHECK(full == render(rate,15,512));
        std::vector<float> sum(full.size());
        for (int r = 0; r < 4; ++r) {
            auto voice = render(rate,1<<r,377);
            REQUIRE(*std::max_element(voice.begin(),voice.end()) > 0.001f);
            for (size_t j = 0; j < sum.size(); ++j) sum[j] += voice[j];
        }
        CHECK(sum == full);
    }
}

TEST_CASE("schema seven retains muted harmony, samples, hidden notes and a deterministic mix") {
    auto eStorage = std::make_unique<Engine>();
    Engine& e = *eStorage;
    Folder f;
    auto old = Project::capture(e);
    e.bass[0].toggle();
    e.bass[1].toggle();
    e.bass[1].toggle();
    e.bass[0].lane(2).set(1,{53,96,61,true});
    e.bass[1].lane(3).set(63,{63,107,43,true},2);
    auto samples = drums::factory(1);
    for (int i = e.kits[1].size(); i < drums::rows; ++i) samples[i] = {};
    e.kits[1].assign(samples);
    const auto p = Project::capture(e);
    auto path = f.dir/"test.fbproj";
    p.save(path);
    auto original = bytes(path);
    CHECK(original.find("\"schemaVersion\":7") != std::string::npos);
    auto loaded = Project::load(path);
    CHECK(loaded == p);
    old.apply(e);
    CHECK_FALSE(e.bass[1].lane(3).get(63,2).enabled);
    loaded.apply(e);
    CHECK(e.bass[1].voices() == 1);
    CHECK(e.bass[1].lane(3).get(63,2).note == 63);
    CHECK(Project::capture(e) == p);
    Wave render{48000,24,1};
    REQUIRE(render.render(p,f.dir/"a.wav"));
    REQUIRE(render.render(loaded,f.dir/"b.wav"));
    CHECK(bytes(f.dir/"a.wav") == bytes(f.dir/"b.wav"));
    for (auto replacement : {"0","3","true","1.5"}) {
        auto text = original;
        text.replace(text.find("\"voicing\":1"),11,"\"voicing\":" + std::string(replacement));
        std::ofstream(path,std::ios::binary) << text;
        CHECK_THROWS(Project::load(path));
    }
}

TEST_CASE("MIDI export and import preserve four concurrent pitches and separate releases") {
    auto eStorage = std::make_unique<Engine>();
    Engine& e = *eStorage;
    Folder f;
    e.bass[0].toggle();
    for (int r = 0; r < 4; ++r) {
        auto& lane = e.bass[0].lane(r);
        lane.loadStarter({});
        for (int i = 0; i <= r; ++i)
            lane.set(i,{36+r*3,98+r,i < r ? 100 : 45,true,false,i < r});
    }
    auto file = f.dir/"chord.mid";
    auto read = [&] { return midi::importPart(file,0,1,1,16,0,50,100,true); };
    midi::exportSequence(file,Project::capture(e),1);
    const auto part = read();
    REQUIRE(part.bank.lanes.size() == 4);
    REQUIRE(part.hits == 4);
    for (int r = 0; r < 4; ++r) {
        CHECK(part.bank.lanes[r][0].note == 36+r*3);
        CHECK(part.bank.lanes[r][0].velocity == 98+r);
        CHECK(part.bank.lanes[r][r].gate == 45);
        CHECK_FALSE(part.bank.lanes[r][r+1].enabled);
    }
    e.bass[0].toggle();
    midi::exportSequence(file,Project::capture(e),1);
    CHECK(read().hits == 1);
}

TEST_CASE("poly MIDI folds overlapping unisons and reports a fifth simultaneous pitch") {
    auto eStorage = std::make_unique<Engine>();
    Engine& e = *eStorage;
    Folder f;
    e.bass[0].toggle();
    for (int r = 0; r < 4; ++r) {
        auto& lane = e.bass[0].lane(r);
        lane.loadStarter({});
        lane.set(0,{48,100,25+r*20,true});
    }
    const auto file = f.dir/"unison.mid";
    midi::exportSequence(file,Project::capture(e),1);
    auto part = midi::importPart(file,0,1,1,16,0,50,100,true);
    CHECK(part.hits == 1);
    CHECK(part.bank.lanes[0][0].gate == 85);
    std::vector<unsigned char> clip{'M','T','h','d',0,0,0,6,0,0,0,1,0,96,'M','T','r','k',0,0,0,44};
    for (unsigned char n = 48; n <= 52; ++n) clip.insert(clip.end(),{0,144,n,95});
    for (unsigned char n = 48; n <= 52; ++n) clip.insert(clip.end(),{static_cast<unsigned char>(n == 48 ? 24 : 0),128,n,0});
    clip.insert(clip.end(),{0,255,47,0});
    std::ofstream(file,std::ios::binary).write(reinterpret_cast<const char*>(clip.data()),std::streamsize(clip.size()));
    auto full = midi::importPart(file,0,1,1,16,0,50,100,true);
    CHECK(full.hits == 4);
    CHECK(full.collisions == 1);
    for (int r = 0; r < 4; ++r) CHECK(full.bank.lanes[r][0].note == 48+r);
}
