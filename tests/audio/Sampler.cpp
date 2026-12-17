#include "export/Wave.h"
#include <memory>
#include <doctest/doctest.h>
#include <bit>
#include <fstream>
#include <random>
#include <thread>

using namespace fb;
namespace fs = std::filesystem;
namespace {
struct Temp {
    fs::path dir = fs::temp_directory_path() / ("freebirth-samples-" + std::to_string(std::random_device{}()));
    Temp() { REQUIRE(fs::create_directory(dir)); }
    ~Temp() { std::error_code ec; fs::remove_all(dir, ec); }
};
std::string bytes(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
void write(const fs::path& file, std::string data) { std::ofstream(file, std::ios::binary) << data; }
drums::Sample testSound(float gain = .5f) {
    std::vector<float> v(1600);
    for (size_t i = 0; i < v.size(); ++i) v[i] = gain * (i < v.size() / 2 ? 1 : -1);
    return drums::Sample::create("Test.wav", 8000, std::move(v));
}
}

TEST_CASE("WAV reader downmix, PCM widths, unusual chunks and bounds") {
    Temp t;
    const auto path = t.dir / "Stereo.wav";
    for (int bits : {16,24,32}) {
        std::string blob;
        auto put = [&](unsigned x, int n) {
            for (int i = 0; i < n; ++i) blob.push_back(char(x >> (8 * i)));
        };
        blob += "RIFF"; put(46 + bits / 2, 4); blob += "WAVEJUNK"; put(1,4); put(0,2);
        blob += "fmt "; put(16,4); put(1,2); put(2,2); put(44100,4);
        put(44100 * (bits / 4),4); put(bits / 4,2); put(bits,2);
        blob += "data"; put(bits / 2,4);
        put(1u << (bits - 2), bits/8); put(0, bits/8);
        put(1u << (bits - 1), bits/8); put(0, bits/8);
        write(path, blob);
        const auto s = drums::Sample::load(path);
        REQUIRE(s.audio->pcm.size() == 2);
        CHECK(s.audio->pcm[0] == 0.25f);
        CHECK(s.audio->pcm[1] == -0.5f);
        for (int offset : {0,4,8,16,22,26,30,32,34,38,42,44,46,50}) {
            auto bad = blob;
            bad[offset] = char(255);
            write(path,bad);
            CHECK_THROWS(drums::Sample::load(path));
        }
    }
    auto s = testSound();
    s.collect(t.dir);
    const auto collected = t.dir / drums::Sample::filename(s.id);
    CHECK(drums::Sample::load(collected).audio->pcm == s.audio->pcm);
    auto bad = bytes(collected);
    bad[60] = char(0xc0);
    bad[61] = char(0x7f);
    write(path,bad);
    CHECK_THROWS(drums::Sample::load(path));
    CHECK_THROWS(drums::Sample::create("Bad.wav", 7999, {1,0}));
    CHECK_THROWS(drums::Sample::create("Bad.wav", 8000, std::vector<float>(80001)));
    CHECK_THROWS(drums::Sample::create("Bad.wav", 192000, std::vector<float>(960001)));
    CHECK(drums::Sample::create("A",8000,{-0.f,1.f}).id == drums::Sample::create("B",8000,{0.f,1.f}).id);
}

TEST_CASE("sample playback latches trim, pitch, reverse, normalized gain and endpoint fades") {
    auto s = testSound();
    s.start = 2500; s.end = 7500; s.normalize = true;
    s.attack = 2; s.fade = 2;
    for (int rate : {8000,44100,48000,96000,768000}) {
        drums::Reader r;
        for (int pitch : {-12,0,12}) for (bool reverse : {true,false}) {
            r.start(s, {pitch,200,100,0,reverse}, rate);
            CHECK(r.length == int(799 * rate / (8000. * std::exp2(pitch / 12.))) + 1);
            CHECK(r.next(*s.audio) == 0);
            while (r.age < rate / 300) r.next(*s.audio);
            CHECK(r.next(*s.audio) == (reverse ? -1.f : 1.f));
            while (r.age < r.length - 1) r.next(*s.audio);
            CHECK(r.next(*s.audio) == 0);
            CHECK(r.next(*s.audio) == 0);
        }
    }
}

TEST_CASE("sample retrigger, live swap and hat priority preserve declick and termination") {
    drums::Machine kit(drums::Kit::round);
    kit.prepare(48000);
    drums::Samples bank;
    bank[drums::closed] = bank[drums::open] = testSound();
    kit.assign(bank);
    kit.block();
    std::array<Step,drums::rows> hits{};
    hits[drums::closed] = hits[drums::open] = {36,127,60,true};
    kit.playHits(hits, 1 << drums::open);
    for (int i = 0; i < 400; ++i) kit.next();
    const float prior = kit.next();
    REQUIRE(prior > .01f);
    kit.playHits(hits, (1 << drums::closed) | (1 << drums::open));
    CHECK_FALSE(kit.active(drums::open));
    CHECK(kit.active(drums::closed));
    CHECK(std::abs(kit.next() - prior) < .02f);
    for (int i = 0; i < 500; ++i) kit.next();
    kit.playHits(hits, 1 << drums::closed);
    CHECK(kit.next() > 0);
    kit.assign({});
    kit.block();
    for (int i = 0; i < 50; ++i) kit.next();
    CHECK(kit.next() == 0);
}

TEST_CASE("factory kit and project collect, move, back up, relink and reproduce mix and dry stem") {
    Temp t;
    auto folder = t.dir / "Original";
    fs::create_directory(folder);
    auto file = folder / "Song.fbproj";
    auto kit = folder / "Custom.fbkit";
    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    auto project = Project::capture(engine);
    project.samples[0] = drums::factory(1);
    project.samples[1][4] = project.samples[0][4];
    auto& kick = project.samples[0][0];
    kick.start = 141; kick.attack = 11; kick.gain = 3; kick.normalize = true;
    project.kits[0][0].reverse = true;
    project.apply(engine);
    const auto preset = DrumPreset::capture(engine.kits[0]);
    preset.save(kit);
    CHECK(DrumPreset::load(kit, 13) == preset);
    CHECK_THROWS(DrumPreset::load(kit, 11));
    project.save(file);
    CHECK(std::distance(fs::directory_iterator(folder / "FreeBirth Samples"), fs::directory_iterator{}) == 13);
    auto updated = project;
    updated.tempo = 143;
    updated.samples[0][0] = testSound();
    updated.save(file);
    fs::rename(folder,t.dir / "Moved");
    folder = t.dir / "Moved";
    file = folder / "Song.fbproj";
    CHECK(Project::load(file) == updated);
    auto old = Project::load(folder / "Song.fbproj.bak");
    CHECK(old == project);
    Wave wave{44100,24,1};
    REQUIRE(wave.render(project,t.dir / "old.wav"));
    REQUIRE(wave.render(old,t.dir / "new.wav"));
    CHECK(bytes(t.dir / "old.wav") == bytes(t.dir / "new.wav"));
    REQUIRE(wave.stems(old,t.dir / "stems"));
    old.samples = {};
    REQUIRE(wave.stems(old,t.dir / "builtin"));
    for (const auto* f : {"01-Acid-A.wav","02-Acid-B.wav","03-Drum-08.wav"})
        CHECK((bytes(t.dir / "stems" / f) == bytes(t.dir / "builtin" / f)) == (f[1] != '3'));
    const auto asset = folder / "FreeBirth Samples" / drums::Sample::filename(updated.samples[0][0].id);
    fs::rename(asset, t.dir / "away.wav");
    auto missing = Project::load(file);
    CHECK(missing.missing());
    CHECK_THROWS(wave.render(missing, t.dir / "missing.wav"));
    CHECK_FALSE(fs::exists(t.dir / "missing.wav"));
    CHECK(missing.samples[0][0].id == drums::Sample::load(t.dir / "away.wav").id);
    write(asset,"corrupt");
    CHECK(Project::load(file).missing());
    CHECK_THROWS(updated.save(file));
    fs::remove(asset);
    fs::rename(t.dir / "away.wav",asset);
    CHECK(Project::load(file) == updated);
    auto invalid = updated;
    invalid.samples[1][4].attack = 0;
    CHECK_THROWS(invalid.save(file));
    invalid.samples[1][4].start = 10000;
    invalid.samples[1][4].attack = 2;
    CHECK_THROWS(invalid.save(file));
    CHECK(Project::load(file) == updated);
}

TEST_CASE("preview is independent of transport, follows mute and stops on panic") {
    auto eStorage = std::make_unique<Engine>();
    Engine& e = *eStorage;
    e.prepare(48000);
    const auto s = testSound();
    e.listen.play(s);
    e.render(nullptr,0,1000);
    CHECK(e.takePeak() > .001f);
    CHECK_FALSE(e.playing());
    e.render(nullptr,0,12000);
    e.takePeak();
    e.mute(true);
    e.listen.play(s);
    e.render(nullptr,0,512);
    CHECK(e.takePeak() == 0);
    e.mute(false);
    e.render(nullptr,0,512);
    CHECK(e.takePeak() > .001f);
    e.mute(true);
    e.render(nullptr,0,512);
    e.takePeak();
    e.render(nullptr,0,111);
    CHECK(e.takePeak() == 0);
    e.mute(false);
    e.listen.play(s);
    e.render(nullptr,0,512);
    e.stop();
    e.render(nullptr,0,100);
    e.takePeak();
    e.render(nullptr,0,241);
    CHECK(e.takePeak() == 0);
}

TEST_CASE("concurrent publication never tears sample ownership or row metadata") {
    drums::Exchange<drums::Samples> inbox;
    const auto a = testSound(), b = testSound(.25f);
    std::atomic<bool> done{false};
    std::thread writer([&] {
        drums::Samples data;
        for (int i = 0; i < 20000; ++i) {
            data.fill(i & 1 ? a : b);
            inbox.publish(data);
        }
        done.store(true);
    });
    bool valid = true;
    do {
        if (inbox.receive())
            for (const auto& s : inbox.read())
                if (!s.audio || s.id != s.audio->id || s.id != inbox.read()[0].id) valid = false;
    } while (!done.load());
    writer.join();
    inbox.receive();
    CHECK(valid);
    CHECK(inbox.read()[0].id == a.id);
}
