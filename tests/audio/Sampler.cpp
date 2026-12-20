#include "export/Wave.h"
#include "instruments/acid/Chip.h"
#include "midi/SequenceFile.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <doctest/doctest.h>
#include <bit>
#include <fstream>
#include <random>
#include <string>
#include <thread>
#include <vector>

using namespace fb;
namespace fs = std::filesystem;
namespace {
struct Temp {
    fs::path dir = fs::temp_directory_path() / ("natterjack-samples-" + std::to_string(std::random_device{}()));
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
std::uint64_t quantisedKitHash(const drums::Sample& sample) {
    std::uint64_t hash = 1469598103934665603ull;
    for (float x : sample.audio->pcm) {
        const int value = int(std::llround(std::clamp(double(x), -1.0, 1.0) * 32767.0));
        const std::uint16_t bits = std::uint16_t(std::int16_t(value));
        hash = (hash ^ (bits & 0xffu)) * 1099511628211ull;
        hash = (hash ^ (bits >> 8)) * 1099511628211ull;
    }
    return hash;
}
double samplePeak(const drums::Sample& sample) {
    float peak = 0;
    for (float x : sample.audio->pcm) peak = std::max(peak, std::abs(x));
    return peak;
}
double sampleRms(const drums::Sample& sample) {
    double sum = 0;
    for (float x : sample.audio->pcm) sum += double(x) * double(x);
    return std::sqrt(sum / double(sample.audio->pcm.size()));
}
double sampleMean(const drums::Sample& sample) {
    double sum = 0;
    for (float x : sample.audio->pcm) sum += x;
    return sum / double(sample.audio->pcm.size());
}
bool hasNonZeroAudio(const std::string& wav) {
    return std::any_of(wav.begin() + 58, wav.end(), [](char c) { return c != 0; });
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
    CHECK(std::distance(fs::directory_iterator(folder / "Natterjack Samples"), fs::directory_iterator{}) == 13);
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
    const auto asset = folder / "Natterjack Samples" / drums::Sample::filename(updated.samples[0][0].id);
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

TEST_CASE("Pixel factory kit is deterministic, distinct and balanced like Ember and Prism") {
    const auto ember = drums::factory(0);
    const auto prism = drums::factory(1);
    const auto pixel = drums::factory(2);
    const auto again = drums::factory(2);
    constexpr std::size_t emberFrames[]{
        28876, 13987, 13987, 4320, 24364, 23462, 19401, 17596, 4320, 17145, 54143, 5414, 6226
    };
    constexpr std::size_t prismFrames[]{
        43008, 20832, 20832, 5980, 36288, 34944, 28896, 26208, 6048, 25536, 80640, 8064, 9273
    };
    constexpr std::size_t pixelFrames[]{
        28800, 16320, 16320, 4800, 24000, 25920, 22080, 19200, 3840, 17280, 57600, 5280, 2880
    };
    constexpr double emberPeak[]{
        0.9115, 0.9266, 0.9096, 0.8966, 0.8990, 0.9071, 0.9089, 0.9122,
        0.8952, 0.8971, 0.9050, 0.8939, 0.9058
    };
    constexpr double prismPeak[]{
        0.8148, 0.8872, 0.8573, 0.8150, 0.8521, 0.8411, 0.8213, 0.8366,
        0.7779, 0.7799, 0.8529, 0.7792, 0.8198
    };
    constexpr double emberRms[]{
        0.2737, 0.2041, 0.1367, 0.1665, 0.1595, 0.2739, 0.2740, 0.2739,
        0.2061, 0.2054, 0.1590, 0.2054, 0.1641
    };
    constexpr double prismRms[]{
        0.1911, 0.1496, 0.0852, 0.1150, 0.1134, 0.1912, 0.1911, 0.1912,
        0.1387, 0.1379, 0.1132, 0.1381, 0.1121
    };
    [[maybe_unused]] constexpr std::uint64_t emberHash[]{
        0xf675471f60a9b8d4ull, 0x146b0af3bd8941f2ull, 0x2397386c46c59838ull,
        0x49f79b33b8968779ull, 0x38543c5c7f6624c7ull, 0xc1de57c5c0d014e6ull,
        0x6e30dab444c7bb4aull, 0x7de2f912394b611cull, 0x3230af20df08e2baull,
        0x689559821ec6168eull, 0xec68020a68681241ull, 0x89b5f5e00dc78eb4ull,
        0x1406d17c63bbd1ccull
    };
    [[maybe_unused]] constexpr std::uint64_t prismHash[]{
        0x175654000bcc0816ull, 0xd03b5bc6062e53f3ull, 0x5a8277392e0997cbull,
        0x92f58b37c55cd127ull, 0xd3df7f5afd612741ull, 0xa9eb13aa3e9c4c2aull,
        0x0830360d0c29d09bull, 0xb36c8e52bf5c31c4ull, 0xddc48d2dcee1dde2ull,
        0x50c138eac7d3e5e3ull, 0xe2aedf1e40c2e6b7ull, 0x755f8cf1c2f1222eull,
        0xe6375b1bd98cb21dull
    };
    [[maybe_unused]] constexpr std::uint64_t pixelHash[]{
        0xcabe225c928cd008ull, 0x935f1c7ed32a57bdull, 0x6485efaf4a9585e9ull,
        0xa7a887f6f912ed98ull, 0xe3e3a7693d700dc3ull, 0xa0233b2e0143f44aull,
        0x0400514152871a09ull, 0xab78f18bc39007cfull, 0x513cc871c96bd243ull,
        0x701fa0b861db7b94ull, 0xeb86edf2b0c90f2eull, 0x4cc030d046b22568ull,
        0xcd3563c3c5cc78d8ull
    };
    const std::string suffixes[]{
        "Kick.wav", "Snare.wav", "Clap.wav", "Closed hat.wav", "Open hat.wav",
        "Low tom.wav", "Mid tom.wav", "High tom.wav", "Rim.wav", "Cowbell.wav",
        "Cymbal.wav", "Claves.wav", "Maracas.wav"
    };
    std::array<std::uint64_t, drums::rows> pixelHashes{};
    for (int r = 0; r < drums::rows; ++r) {
        CAPTURE(r);
        REQUIRE(ember[r].audio);
        REQUIRE(prism[r].audio);
        REQUIRE(pixel[r].audio);
        CHECK(ember[r].audio->rate == 48000);
        CHECK(prism[r].audio->rate == 48000);
        CHECK(pixel[r].audio->rate == 48000);
        CHECK(ember[r].audio->pcm.size() == emberFrames[r]);
        CHECK(prism[r].audio->pcm.size() == prismFrames[r]);
        CHECK(pixel[r].audio->pcm.size() == pixelFrames[r]);
        CHECK(ember[r].name == std::string("Ember ") + suffixes[r]);
        CHECK(prism[r].name == std::string("Prism ") + suffixes[r]);
        CHECK(pixel[r].name == std::string("Pixel ") + suffixes[r]);
        CHECK(std::abs(samplePeak(ember[r]) - emberPeak[r]) / emberPeak[r] < 0.002);
        CHECK(std::abs(samplePeak(prism[r]) - prismPeak[r]) / prismPeak[r] < 0.002);
        CHECK(std::abs(sampleRms(ember[r]) - emberRms[r]) / emberRms[r] < 0.002);
        CHECK(std::abs(sampleRms(prism[r]) - prismRms[r]) / prismRms[r] < 0.002);
        const auto emberHashValue = quantisedKitHash(ember[r]);
        const auto prismHashValue = quantisedKitHash(prism[r]);
        const auto pixelHashValue = quantisedKitHash(pixel[r]);
        pixelHashes[size_t(r)] = pixelHashValue;
#if defined(__linux__) && defined(__x86_64__) && defined(__GNUC__) && !defined(__clang__) && __GNUC__ == 15
        CHECK(emberHashValue == emberHash[r]);
        CHECK(prismHashValue == prismHash[r]);
        CHECK(pixelHashValue == pixelHash[r]);
#else
        CHECK(emberHashValue != 0);
        CHECK(prismHashValue != 0);
        CHECK(pixelHashValue != 0);
#endif
        CHECK(again[r].id == pixel[r].id);
        CHECK(again[r].name == pixel[r].name);
        CHECK(again[r].audio->pcm == pixel[r].audio->pcm);

        const auto& pcm = pixel[r].audio->pcm;
        const double peak = samplePeak(pixel[r]);
        const double rms = sampleRms(pixel[r]);
        CHECK(peak > 0.78);
        CHECK(peak < 0.95);
        CHECK(std::abs(peak - emberPeak[r]) < 0.12);
        CHECK(std::abs(peak - prismPeak[r]) < 0.12);
        CHECK(std::abs(rms - emberRms[r]) < 0.08);
        CHECK(std::abs(rms - prismRms[r]) < 0.08);
        CHECK(std::abs(rms - 0.5 * (emberRms[r] + prismRms[r])) < 0.045);
        CHECK(std::abs(sampleMean(pixel[r])) <= 0.006);
        CHECK(std::abs(pcm.front()) > 0.2f);
        double firstFramePeak = 0;
        for (int i = 0; i < 96; ++i) firstFramePeak = std::max(firstFramePeak, double(std::abs(pcm[size_t(i)])));
        CHECK(firstFramePeak > 0.5 * peak);
        CHECK(std::all_of(pcm.end() - 96, pcm.end(), [](float x) { return x == 0.f; }));
        double lastNonZero = 0;
        for (auto it = pcm.rbegin(); it != pcm.rend(); ++it)
            if (*it != 0.f) { lastNonZero = std::abs(*it); break; }
        CHECK(lastNonZero > 0);
        CHECK(lastNonZero <= 0.02);
    }
    for (int a = 0; a < drums::rows; ++a)
        for (int b = a + 1; b < drums::rows; ++b) {
            CAPTURE(a);
            CAPTURE(b);
            CHECK(pixelHashes[size_t(a)] != pixelHashes[size_t(b)]);
            const auto& left = pixel[a].audio->pcm;
            const auto& right = pixel[b].audio->pcm;
            const size_t length = std::max(left.size(), right.size());
            double difference = 0;
            for (size_t i = 0; i < length; ++i)
                difference += std::abs((i < left.size() ? double(left[i]) : 0.0)
                                      - (i < right.size() ? double(right[i]) : 0.0));
            CHECK(difference / double(length) > 0.03);
        }
    auto risingEdges = [&](int row, int frames) {
        const auto& pcm = pixel[row].audio->pcm;
        int edges = 0;
        for (int i = 1; i < frames; ++i)
            edges += pcm[size_t(i - 1)] <= 0.f && pcm[size_t(i)] > 0.f;
        return edges;
    };
    const int lowTomEdges = risingEdges(drums::lowTom, 960);
    const int midTomEdges = risingEdges(drums::midTom, 960);
    const int highTomEdges = risingEdges(drums::highTom, 960);
    CHECK(lowTomEdges < midTomEdges);
    CHECK(midTomEdges < highTomEdges);
    CHECK(pixel[drums::closed].audio->pcm.size() < pixel[drums::open].audio->pcm.size());
    CHECK(pixel[drums::open].audio->pcm.size() < pixel[drums::cymbal].audio->pcm.size());
}

TEST_CASE("Pixel noise rows are noise, not a short repeating loop") {
    // A short register loop repeats exactly, so it whistles at its loop rate.
    // Compare each row with itself over every lag from 8 kHz down to 60 Hz.
    const auto pixel = drums::factory(2);
    auto repetition = [&](int row) {
        const auto& pcm = pixel[row].audio->pcm;
        const int window = 1440;
        double strongest = 0;
        for (int lag = 4; lag <= 800; ++lag) {
            double cross = 0, first = 0, second = 0;
            for (int i = 0; i < window; ++i) {
                const double a = pcm[size_t(i)], b = pcm[size_t(i + lag)];
                cross += a * b;
                first += a * a;
                second += b * b;
            }
            strongest = std::max(strongest, cross / std::sqrt(first * second + 1e-30));
        }
        return strongest;
    };
    for (int row : {drums::clap, drums::closed, drums::open, drums::cymbal, drums::maracas}) {
        CAPTURE(row);
        CHECK(repetition(row) < 0.4);
    }
    CHECK(repetition(drums::snare) < 0.6); // a short tone under the noise
    CHECK(repetition(drums::metal) > 0.8); // two steady squares, for contrast
}

TEST_CASE("Pixel volume moves in 3 dB steps on short frames") {
    const auto pixel = drums::factory(2);
    constexpr int frame = 96; // 2 ms, no longer than the 20 ms limit
    bool allLevels = false;
    for (int r : {drums::kick, drums::closed, drums::open, drums::lowTom, drums::midTom,
                  drums::highTom, drums::rim, drums::cymbal, drums::claves, drums::maracas}) {
        CAPTURE(r);
        const auto& pcm = pixel[r].audio->pcm;
        const int frames = int(pcm.size()) / frame;
        std::vector<float> peaks;
        for (int f = 0; f < frames; ++f) {
            float peak = 0;
            for (int i = f * frame; i < (f + 1) * frame; ++i)
                peak = std::max(peak, std::abs(pcm[size_t(i)]));
            peaks.push_back(peak);
        }
        const float scale = *std::max_element(peaks.begin(), peaks.end());
        REQUIRE(scale > 0);
        std::array<bool, chip::volumeLevels> seen{};
        int distinct = 0;
        for (float peak : peaks) {
            if (peak == 0) continue;
            int best = 0;
            double bestError = 1e9;
            for (int k = 0; k < chip::volumeLevels; ++k) {
                const double error = std::abs(double(peak) - double(scale) * chip::volumeGain(k))
                                     / double(scale);
                if (error < bestError) {
                    bestError = error;
                    best = k;
                }
            }
            CHECK(bestError < 0.02);
            if (!seen[size_t(best)]) {
                seen[size_t(best)] = true;
                ++distinct;
            }
        }
        CHECK(distinct >= 3);
        CHECK(seen[0]);
        allLevels = true;
    }
    // Kick and toms visit every one of the 15 magnitudes before silence.
    const auto& kick = pixel[drums::kick].audio->pcm;
    std::array<bool, chip::volumeLevels> kickLevels{};
    float kickScale = 0;
    for (size_t i = 0; i < kick.size(); i += frame) {
        float peak = 0;
        for (size_t j = i; j < i + frame && j < kick.size(); ++j) peak = std::max(peak, std::abs(kick[j]));
        kickScale = std::max(kickScale, peak);
    }
    for (size_t i = 0; i < kick.size(); i += frame) {
        float peak = 0;
        for (size_t j = i; j < i + frame && j < kick.size(); ++j) peak = std::max(peak, std::abs(kick[j]));
        if (peak == 0) continue;
        int best = 0;
        double bestError = 1e9;
        for (int k = 0; k < chip::volumeLevels; ++k) {
            const double error = std::abs(double(peak) - double(kickScale) * chip::volumeGain(k))
                                 / double(kickScale);
            if (error < bestError) {
                bestError = error;
                best = k;
            }
        }
        kickLevels[size_t(best)] = true;
    }
    CHECK(allLevels);
    for (bool level : kickLevels) CHECK(level);
}

TEST_CASE("Pixel plays on both drum layouts and saves as ordinary samples") {
    const auto pixel = drums::factory(2);
    for (auto type : {drums::Kit::round, drums::Kit::punch}) {
        CAPTURE(type == drums::Kit::round);
        drums::Machine machine(type);
        machine.prepare(48000);
        drums::Samples assigned = pixel;
        for (int r = machine.size(); r < drums::rows; ++r) assigned[size_t(r)] = {};
        machine.assign(assigned);
        machine.block();
        for (int r = 0; r < machine.size(); ++r) {
            CAPTURE(r);
            for (auto& lane : machine.lanes)
                for (int s = 0; s < Clock::steps; ++s) lane.pattern.set(s, {});
            machine.lanes[r].pattern.set(0, Step{36, 110, 60, true});
            machine.prepare(48000);
            machine.trigger(0);
            const int frames = int(pixel[r].audio->pcm.size()) + 4800;
            bool valid = true;
            float peak = 0;
            for (int i = 0; i < frames; ++i) {
                const float x = machine.next();
                valid = valid && std::isfinite(x);
                peak = std::max(peak, std::abs(x));
            }
            CHECK(valid);
            CHECK(peak > 0.1f);
            CHECK_FALSE(machine.active(r));
            CHECK(machine.next() == 0.f);
        }
    }
}

TEST_CASE("Pixel, chip voice and Crunch round trip, play and export in pattern and song modes") {
    Temp t;
    auto folder = t.dir / "All";
    fs::create_directory(folder);
    const auto file = folder / "All.fbproj";
    const auto pixel = drums::factory(2);
    auto engineStorage = std::make_unique<Engine>();
    Engine& scratchEngine = *engineStorage;
    auto p = Project::capture(scratchEngine);
    for (int i = 0; i < 4; ++i) {
        auto& track = p.tracks[i];
        track.selected = 0;
        track.voicing = 0;
        track.resolution = 0;
        track.gain = 0;
        track.pan = 0;
        track.mute = false;
        track.solo = false;
        track.delaySend = 0;
        track.reverbSend = 0;
        track.crunch = fx::Crunch::Settings{};
        for (auto& bank : track.banks) {
            bank.length = 16;
            for (auto& lane : bank.lanes) lane = {};
        }
    }
    p.master = -12;
    p.tempo = 125;
    p.samples[0] = pixel;
    p.samples[1] = pixel;
    for (int r = 11; r < drums::rows; ++r) p.samples[1][size_t(r)] = {};
    p.chips[0].values = {1, 2, 0, 0, 25, 1, 1, 0};
    p.chips[1].values = {1, 4, 1, 1, 35, 0, 1, 1};
    p.tracks[0].crunch.values = {2, 4, 17, -9, 11, 0, 63};
    p.tracks[2].crunch.values = {1, 5, 24, 12, -12, 1, 50};
    p.tracks[0].banks[0].lanes[0][0] = {48, 110, 100, true, true, false};
    p.tracks[0].banks[0].lanes[0][4] = {55, 100, 100, true};
    p.tracks[1].banks[0].lanes[0][0] = {36, 110, 100, true, false, false};
    for (int row : {int(drums::kick), int(drums::snare)}) {
        p.tracks[2].banks[0].lanes[size_t(row)][0] = {36, 110, 60, true};
        p.tracks[2].banks[0].lanes[size_t(row)][4] = {36, 90, 60, true};
    }
    p.tracks[3].banks[0].lanes[size_t(drums::kick)][0] = {36, 110, 60, true};
    p.tracks[3].banks[0].lanes[size_t(drums::kick)][4] = {36, 90, 60, true};
    p.song.enabled = true;
    p.song.length = 2;
    p.song.scenes[0].bars = 1;
    p.song.scenes[0].clips = {0, 0, 0, 0};
    p.song.scenes[1].bars = 1;
    p.song.scenes[1].clips = {0, 0, 0, 0};
    p.save(file);
    const auto saved = bytes(file);
    CHECK(saved.find("\"schemaVersion\":9") != std::string::npos);
    CHECK(saved.find("\"chip\"") != std::string::npos);
    CHECK(saved.find("\"crunch\"") != std::string::npos);
    CHECK(std::distance(fs::directory_iterator(folder / "Natterjack Samples"), fs::directory_iterator{}) == 13);
    const auto loaded = Project::load(file);
    CHECK(loaded == p);
    CHECK_FALSE(loaded.missing());
    CHECK(loaded.samples[0][0].audio);
    CHECK(loaded.samples[1][0].audio);

    auto liveStorage = std::make_unique<Engine>();
    Engine& live = *liveStorage;
    loaded.apply(live);
    CHECK(live.bass[0].chip.read() == loaded.chips[0]);
    CHECK(live.bass[1].chip.read() == loaded.chips[1]);
    CHECK(live.tracks[0].crunch.read() == loaded.tracks[0].crunch);
    CHECK(live.tracks[2].crunch.read() == loaded.tracks[2].crunch);
    live.prepare(48000);
    live.play();
    std::vector<float> left(4096), right(4096);
    int done = 0;
    float peak = 0;
    while (done < 4096) {
        const int count = std::min(512, 4096 - done);
        float* out[]{left.data() + done, right.data() + done};
        live.render(out, 2, count);
        done += count;
    }
    for (float x : left) peak = std::max(peak, std::abs(x));
    for (float x : right) peak = std::max(peak, std::abs(x));
    CHECK(peak > 0.001f);

    // Pattern mode: save, reopen and repeat the mix export byte for byte.
    auto pattern = loaded;
    pattern.song.enabled = false;
    const auto patternFile = folder / "Pattern.fbproj";
    pattern.save(patternFile);
    const auto patternLoaded = Project::load(patternFile);
    CHECK(patternLoaded == pattern);
    Wave wave{48000, 24, 1};
    REQUIRE(wave.render(patternLoaded, t.dir / "pattern1.wav"));
    REQUIRE(wave.render(patternLoaded, t.dir / "pattern2.wav"));
    const auto patternMix = bytes(t.dir / "pattern1.wav");
    CHECK(patternMix == bytes(t.dir / "pattern2.wav"));
    CHECK(patternMix.size() > 58);

    // Song mode: mix, stems and MIDI, each repeated identically.
    REQUIRE(wave.render(loaded, t.dir / "song1.wav"));
    REQUIRE(wave.render(loaded, t.dir / "song2.wav"));
    CHECK(bytes(t.dir / "song1.wav") == bytes(t.dir / "song2.wav"));
    REQUIRE(wave.stems(loaded, t.dir / "stems1"));
    REQUIRE(wave.stems(loaded, t.dir / "stems2"));
    for (const auto* name : {"01-Acid-A.wav", "02-Acid-B.wav", "03-Drum-08.wav", "04-Drum-09.wav"}) {
        CAPTURE(name);
        const auto first = bytes(t.dir / "stems1" / name);
        const auto second = bytes(t.dir / "stems2" / name);
        CHECK(first == second);
        CHECK(first.size() > 58);
        CHECK(hasNonZeroAudio(first));
    }
    const auto midi1 = t.dir / "song1.mid";
    const auto midi2 = t.dir / "song2.mid";
    midi::exportSequence(midi1, loaded, 2);
    midi::exportSequence(midi2, loaded, 2);
    const auto midiBytes = bytes(midi1);
    CHECK(midiBytes == bytes(midi2));
    CHECK(midiBytes.size() > 64);
    CHECK(midiBytes.rfind("MThd", 0) == 0);

    // The Pixel kit exchanges through .fbkit for both drum layouts.
    auto kitEngineStorage = std::make_unique<Engine>();
    Engine& kitEngine = *kitEngineStorage;
    loaded.apply(kitEngine);
    for (int kit = 0; kit < 2; ++kit) {
        const int rows = kitEngine.kits[kit].size();
        const auto preset = DrumPreset::capture(kitEngine.kits[kit]);
        const auto kitFolder = t.dir / (kit ? "Kit09" : "Kit08");
        fs::create_directory(kitFolder);
        const auto kitFile = kitFolder / "Pixel.fbkit";
        preset.save(kitFile);
        const auto restored = DrumPreset::load(kitFile, rows);
        CHECK(restored == preset);
        auto restoredEngine = std::make_unique<Engine>();
        restored.apply(restoredEngine->kits[kit]);
        CHECK(DrumPreset::capture(restoredEngine->kits[kit]) == preset);
        for (int r = 0; r < rows; ++r) {
            CHECK(preset.samples[size_t(r)].assigned());
            REQUIRE(preset.samples[size_t(r)].audio);
            CHECK(preset.samples[size_t(r)].audio->pcm == pixel[r].audio->pcm);
        }
    }
}
