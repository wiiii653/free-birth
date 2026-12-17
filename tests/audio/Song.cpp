#include "sequencer/Session.h"
#include <memory>
#include <doctest/doctest.h>
#include <cmath>

using namespace fb;

TEST_CASE("song scene entry latches all four clips, repeats polymeter and restarts on a loop") {
    auto eStorage = std::make_unique<Engine>();
    Engine& e = *eStorage;
    Song song;
    song.enabled = true;
    song.length = 2;
    song.scenes[0].bars = 2;
    song.scenes[1].clips = {1, Scene::rest, Scene::rest, Scene::rest};
    e.tracks[0].setLength(15);
    e.selectSlot(0, 3);
    e.timeline.apply(song);
    e.prepare(48000);
    e.play();
    e.render(nullptr, 0, 96000);
    CHECK(e.timeline.position.load() == 0);
    CHECK(e.tracks[0].position.load() == 0);
    song.scenes[0].clips[0] = Scene::rest;
    e.timeline.apply(song);
    e.render(nullptr, 0, 1);
    CHECK(e.timeline.bar.load() == 1);
    CHECK(e.tracks[0].position.load() == 1);
    e.render(nullptr, 0, 95999);
    CHECK(e.timeline.position.load() == 0);
    e.setTempo(150);
    e.render(nullptr, 0, 1);
    CHECK(e.timeline.position.load() == 1);
    CHECK(e.tracks[0].selected() == 3);
    CHECK(e.tracks[0].position.load() == 0);
    CHECK(e.tracks[1].position.load() == -1);
    e.render(nullptr, 0, 76800);
    CHECK(e.timeline.position.load() == 0);
    CHECK(e.tracks[0].position.load() == -1);
    song.enabled = false;
    e.timeline.apply(song);
    e.render(nullptr, 0, 76800);
    CHECK(e.timeline.position.load() == -1);
    CHECK(e.tracks[0].position.load() == 0);
}

TEST_CASE("external Start, Stop, Continue, dropout and internal takeover") {
    auto eStorage = std::make_unique<Engine>();
    Engine& e = *eStorage;
    e.prepare(48000);
    auto& in = e.midiIn;
    in.receive(0xfa);
    CHECK_FALSE(in.read().playing);
    in.arm(true);
    in.receive(0xfa);
    e.render(nullptr, 0, 128);
    CHECK_FALSE(e.playing());
    for (int i = 0; i < 13; ++i) {
        in.receive(0xf8);
        e.render(nullptr, 0, 1000);
    }
    e.render(nullptr, 0, 1);
    CHECK(e.clockBpm.load() == 120);
    CHECK(e.step() == 2);
    in.receive(0xfc);
    in.receive(0xf8);
    e.render(nullptr, 0, 48000);
    CHECK_FALSE(e.playing());
    CHECK(e.step() == 2);
    in.receive(0xfb);
    for (int i = 0; i < 6; ++i) {
        in.receive(0xf8);
        e.render(nullptr, 0, 1000);
    }
    e.render(nullptr, 0, 1);
    CHECK(e.step() == 3);
    for (int i = 0; i < 200; ++i) e.render(nullptr, 0, 128);
    CHECK_FALSE(e.playing());
    CHECK_FALSE(in.read().playing);
    in.receive(0xfa);
    in.receive(0xf8);
    e.render(nullptr, 0, 64);
    CHECK(e.step() == 0);
    CHECK(e.playing());
    e.stop();
    e.play();
    e.render(nullptr, 0, 6001);
    CHECK_FALSE(in.external());
    CHECK(e.step() == 1);
}

TEST_CASE("MIDI learn is channel specific and song history restores mixer, bindings and scenes") {
    auto eStorage = std::make_unique<Engine>();
    Engine& e = *eStorage;
    SessionHistory history;
    history.reset(e);
    auto& in = e.midiIn;
    in.receive(0xb3, 74, 42);
    in.receive(0xb3, 74, 127);
    const int key = in.lastKey();
    CHECK(key == 3 * 128 + 74);
    CHECK(in.take(74) == -1);
    e.mapping.bind(3, key);
    e.mapping.bind(5, key);
    CHECK(e.mapping.keys[3] == -1);
    Session::control(e, 5, in.take(key));
    CHECK(e.tracks[1].pan.load() == 100);
    CHECK(in.take(key) == -1);
    history.record(e);
    Session::control(e, 8 + fx::bass, 0);
    Song s;
    s.enabled = true;
    s.scenes[15] = {{Scene::rest, 3, 2, 1}, 8};
    e.timeline.apply(s);
    history.move(e, false);
    CHECK(e.effects.values[fx::bass].load() == 0);
    CHECK_FALSE(e.timeline.read().enabled);
    history.move(e, false);
    CHECK(e.mapping.keys[5] == -1);
    CHECK(e.tracks[1].pan.load() == 0);
    history.move(e, true);
    history.move(e, true);
    CHECK(e.timeline.read() == s);
    CHECK(e.effects.values[fx::bass].load() == -12);
    CHECK(e.tracks[1].pan.load() == 100);
}

TEST_CASE("scene packing round trips every clip value with extreme bars, duration and carry") {
    for (int bars : {1, 8})
        for (int duration : {0, 1, 127, 128})
            for (bool carry : {false, true})
                for (int clip = Scene::rest; clip < Pattern::slots; ++clip) {
                    Scene scene;
                    scene.clips = {clip, clip == Scene::rest ? 15 : Scene::rest, clip, 4};
                    scene.bars = bars;
                    scene.duration = duration;
                    scene.carry = carry;
                    CHECK(Scene::unpack(scene.pack()) == scene);
                }
    Scene four;
    four.clips = {4, 4, 4, 4};
    CHECK(Scene::unpack(four.pack()).clips[0] == 4);
    CHECK(Scene::rest != 4);
    Song song;
    song.length = Song::capacity;
    for (int i = 0; i < Song::capacity; ++i) {
        song.scenes[i].clips = {i % 16, (15 - i % 16) % 16, i == 7 ? Scene::rest : (i + 4) % 16, Scene::rest};
        song.scenes[i].bars = 1 + i % 8;
        song.scenes[i].duration = (i % 9) * 16;
        song.scenes[i].carry = i % 2 == 0;
    }
    Timeline timeline;
    timeline.apply(song);
    CHECK(timeline.read() == song);
}

TEST_CASE("playback crosses scene 16 to 17 and loops from scene 64 to 1 in uneven blocks") {
    for (bool carry : {false, true}) {
        auto eStorage = std::make_unique<Engine>();
        Engine& e = *eStorage;
        e.prepare(48000);
        e.setTempo(300);
        Song song;
        song.enabled = true;
        song.length = Song::capacity;
        for (int i = 0; i < Song::capacity; ++i) {
            song.scenes[i].clips = {0, Scene::rest, Scene::rest, Scene::rest};
            song.scenes[i].duration = 1;
        }
        song.scenes[16].carry = carry;
        song.scenes[63].carry = carry;
        e.timeline.apply(song);
        e.play();
        const int sizes[]{17, 501, 1200, 999, 2399, 37, 888};
        int previous = -1, position16 = -1, position63 = -1;
        bool wrapped = false;
        for (int block = 0; block < 100000 && !wrapped; ++block) {
            e.render(nullptr, 0, sizes[block % 7]);
            const int now = e.timeline.position.load();
            if (now == previous) continue;
            if (now == 16) position16 = e.tracks[0].position.load();
            if (now == 63) position63 = e.tracks[0].position.load();
            if (previous == 63 && now == 0) {
                wrapped = true;
                CHECK(e.tracks[0].position.load() == 0);
            }
            previous = now;
        }
        CHECK(position16 == (carry ? 1 : 0));
        CHECK(position63 == (carry ? 1 : 0));
        CHECK(wrapped);
    }
}

TEST_CASE("song playback, rests and carry use pattern slots above three") {
    auto eStorage = std::make_unique<Engine>();
    Engine& e = *eStorage;
    e.prepare(48000);
    e.selectSlot(0, 15);
    e.tracks[0].setLength(15);
    e.selectSlot(2, 4);
    e.tracks[2].setLength(7);
    Song song;
    song.enabled = true;
    song.length = 2;
    song.scenes[0] = {{15, Scene::rest, 4, 9}, 1, 0, false};
    song.scenes[1] = {{15, Scene::rest, 4, 9}, 1, 0, true};
    e.timeline.apply(song);
    e.play();
    e.render(nullptr, 0, 96000);
    CHECK(e.timeline.position.load() == 0);
    CHECK(e.tracks[0].sounding.load() == 15);
    CHECK(e.tracks[1].sounding.load() == Scene::rest);
    CHECK(e.tracks[2].sounding.load() == 4);
    CHECK(e.tracks[3].sounding.load() == 9);
    CHECK(e.tracks[0].position.load() == 0);
    CHECK(e.tracks[1].position.load() == -1);
    e.render(nullptr, 0, 1);
    CHECK(e.timeline.position.load() == 1);
    CHECK(e.tracks[0].sounding.load() == 15);
    CHECK(e.tracks[0].position.load() == 1);
    CHECK(e.tracks[2].position.load() == 2);
    CHECK(e.tracks[1].position.load() == -1);
}

TEST_CASE("a stale timeout cannot cancel a new MIDI pulse or restart") {
    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    auto& in = engine.midiIn;
    in.arm(true);
    in.receive(0xfa);
    auto stale = in.read();
    CHECK_FALSE(engine.playing());
    in.receive(0xf8);
    CHECK_FALSE(in.timeout(stale));
    CHECK(engine.playing());
    stale = in.read();
    in.receive(0xfa);
    in.receive(0xf8);
    CHECK_FALSE(in.timeout(stale));
    CHECK(in.timeout(in.read()));
    CHECK_FALSE(engine.playing());
    in.receive(0xfb);
    CHECK(engine.playing());
    engine.stop();
    in.receive(0xfa);
    in.receive(0xf8);
    CHECK_FALSE(engine.playing());
}
