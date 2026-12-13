#include "audio/Engine.h"
#include <doctest/doctest.h>
#include <vector>

using namespace fb;

namespace {
using Out = midi::Output;
using Msg = Out::Message;
using Time = Out::Time;
struct Receiver {
    midi::Sender sink;
    std::vector<Msg> messages;
    void read(Out& port, Time now = ~Time{}) {
        sink.pump(port,now,[this](Msg msg){ messages.push_back(msg); });
    }
};
void emptyAcid(Engine& e) {
    for (auto& synth : e.bass)
        synth.pattern.loadStarter({});
}
}

TEST_CASE("MIDI out stays opt-in, follows straight clock at uneven block sizes and ignores swing") {
    for (int rate : {44100,48000,96000}) {
        Engine e;
        e.prepare(rate);
        e.setTempo(137);
        e.swing.store(68);
        e.play();
        e.render(nullptr,0,100);
        Out::Event event;
        CHECK_FALSE(e.midiOut.pop(~Time{},event));
        e.stop();
        e.midiOut.route(Out::clockBit);
        e.play();
        const Time lookahead = Time(513)*1000000/rate;
        int pulses = 0;
        for (int start = 0; start < rate*2;) {
            const int count = std::min(rate*2-start,start % 2 ? 257 : 512+1);
            const Time stamp = Time(start)*1000000/rate;
            e.render(nullptr,0,count,-1,stamp);
            while (e.midiOut.pop(~Time{},event)) {
                if (event.data.status == 0xfa) {
                    CHECK(event.micros == lookahead);
                    continue;
                }
                CHECK(event.data.status == 0xf8);
                const auto frame = (Time(pulses)*rate*60+137*24-1)/(137*24);
                CHECK(event.micros == lookahead + stamp + ((frame-start)*1000000+rate/2)/rate);
                ++pulses;
            }
            start += count;
        }
        CHECK(pulses == 110);
    }
}

TEST_CASE("MIDI out preserves tied pitches, independent gates, shifts, chance and ratchets") {
    Engine e;
    e.prepare(48000);
    e.midiOut.route(1);
    emptyAcid(e);
    e.bass[0].toggle();
    auto& a = e.bass[0];
    a.pattern.set(0,{48,100,10,true,false,true});
    a.pattern.set(1,{48,90,50,true});
    a.lane(1).set(0,{55,85,50,true,false,false,100,2});
    a.lane(2).set(0,{60,85,50,true,false,false,0});
    Step shifted{62,99,50,true};
    shifted.shift = 10;
    a.lane(3).set(0,shifted);
    e.play();
    e.render(nullptr,0,10000,-1,3000);
    Receiver r;
    r.read(e.midiOut,43000);
    CHECK(r.messages == std::vector<Msg>{{0x90,48,100},{0x90,55,85}});
    r.read(e.midiOut,55499);
    CHECK(r.messages.size() == 2);
    r.read(e.midiOut,55500);
    CHECK(r.messages.back() == Msg{0x90,62,99});
    r.messages.clear();
    r.read(e.midiOut);
    CHECK(r.messages == std::vector<Msg>{{0x80,55},{0x90,55,85},{0x80,62},{0x80,55},{0x80,48}});
}

TEST_CASE("MIDI out balances unisons, drops disabled voices and restores a route after stop") {
    Engine e;
    emptyAcid(e);
    e.bass[1].toggle();
    e.prepare(48000);
    e.midiOut.route(2);
    for (int i = 0; i < 2; ++i) e.bass[1].lane(i).set(0,{50,90+i,100,true});
    e.bass[1].lane(3).set(0,{60,95,100,true});
    e.play();
    e.render(nullptr,0,1);
    Receiver r;
    r.read(e.midiOut);
    CHECK(r.messages == std::vector<Msg>{{0x91,50,90},{0x81,50},{0x91,50,91},{0x91,60,95}});
    e.bass[1].toggle();
    e.render(nullptr,0,1);
    r.read(e.midiOut);
    CHECK(r.messages.size() == 5);
    CHECK(r.messages.back() == Msg{0x81,60});
    e.stop();
    e.play();
    e.render(nullptr,0,1);
    r.read(e.midiOut);
    CHECK(r.messages.size() == 7);
    CHECK(r.messages[5] == Msg{0x81,50});
    CHECK(r.messages.back() == Msg{0x91,50,90});
}

TEST_CASE("MIDI out silences notes on mute and solo and cancels future sends without another callback") {
    Engine e;
    e.prepare(48000);
    e.midiOut.route(3|Out::clockBit);
    emptyAcid(e);
    for (auto& a : e.bass) a.pattern.set(0,{42,100,100,true});
    e.play();
    Receiver r;
    e.render(nullptr,0,2000,-1,500);
    r.read(e.midiOut,40500);
    CHECK(r.messages == std::vector<Msg>{{0xfa},{0xf8},{0x90,42,100},{0x91,42,100}});
    e.tracks[0].solo.store(1);
    e.render(nullptr,0,1,-1,43000);
    e.mute(true);
    e.render(nullptr,0,2000,-1,43100);
    r.read(e.midiOut,83100);
    REQUIRE(r.messages.size() == 8);
    CHECK(r.messages[5] == Msg{0x81,42});
    CHECK(r.messages[6] == Msg{0xf8});
    CHECK(r.messages.back() == Msg{0x80,42});
    e.stop();
    r.read(e.midiOut);
    CHECK(r.messages.size() == 9);
    CHECK(r.messages.back() == Msg{0xfc});
    e.stop();
    r.read(e.midiOut);
    CHECK(r.messages.size() == 9);
}

TEST_CASE("MIDI out uses drum channels, closed hat priority, choke and a finite drum gate") {
    Engine e;
    e.prepare(48000);
    e.midiOut.route(12);
    for (auto& kit : e.kits)
        for (auto& row : kit.lanes) row.pattern.loadStarter({});
    auto& kit = e.kits[0];
    kit.lanes[drums::open].pattern.set(0,{36,65,100,true});
    kit.lanes[drums::closed].pattern.set(0,{36,95,100,true});
    e.kits[1].lanes[drums::kick].pattern.set(0,{36,110,100,true});
    e.play();
    e.render(nullptr,0,1440);
    Receiver r;
    r.read(e.midiOut);
    CHECK(r.messages == std::vector<Msg>{{0x99,42,95},{0x9a,36,110}});
    e.render(nullptr,0,1);
    r.read(e.midiOut);
    CHECK(r.messages.size() == 4);
    CHECK(r.messages.back() == Msg{0x8a,36});
    e.stop();
    e.setTempo(300);
    e.tracks[2].resolution.store(3);
    kit.lanes[drums::closed].pattern.set(0,{});
    kit.lanes[drums::closed].pattern.set(1,{36,91,100,true});
    e.play();
    e.render(nullptr,0,1201);
    r.read(e.midiOut);
    CHECK(r.messages[6] == Msg{0x89,46});
    CHECK(r.messages[7] == Msg{0x99,42,91});
}

TEST_CASE("MIDI out skips count-in, external clock, audition and stem rendering") {
    Engine e;
    e.prepare(48000);
    e.midiOut.route(31);
    Receiver r;
    e.player.select(0);
    e.player.post(48,100,0);
    e.render(nullptr,0,512);
    r.read(e.midiOut);
    CHECK(r.messages.empty());
    e.stop();
    REQUIRE(e.recordNotes(true));
    e.render(nullptr,0,96000);
    r.read(e.midiOut);
    CHECK(r.messages.empty());
    e.render(nullptr,0,1);
    r.read(e.midiOut);
    REQUIRE(r.messages.size() >= 2);
    CHECK(r.messages[0] == Msg{0xfa});
    CHECK(r.messages[1] == Msg{0xf8});
    e.stop();
    r.read(e.midiOut);
    r.messages.clear();
    e.midiIn.arm(true);
    e.midiIn.receive(0xfa);
    e.midiIn.receive(0xf8);
    e.render(nullptr,0,256);
    e.stop();
    e.play();
    e.render(nullptr,0,256,1);
    r.read(e.midiOut);
    CHECK(r.messages.empty());
}

TEST_CASE("MIDI out overflow flushes delivered notes and rejects stale events after port change") {
    Out port;
    Receiver r;
    port.route(31);
    port.block(port.epoch(),0,48000,128,15,true,{1,1});
    port.frame(0,120,false);
    port.synth(0,0,{42,100,100,true});
    r.read(port);
    for (unsigned i = 0; i <= Out::capacity; ++i) port.drum(2,0,110);
    CHECK(port.overloaded());
    r.read(port);
    CHECK(r.messages == std::vector<Msg>{{0xfa},{0xf8},{0x90,42,100},{0xfc},{0x80,42}});
    port.route(1);
    port.block(port.epoch(),10,48000,128,15,true,{1,1});
    port.synth(0,0,{48,80,100,true});
    port.route(0);
    r.read(port);
    CHECK(r.messages.size() == 5);
    CHECK_FALSE(port.overloaded());
}

TEST_CASE("MIDI out stops on direct sync changes and cancellation during device send") {
    Engine e;
    e.prepare(48000);
    e.midiOut.route(1|Out::clockBit);
    e.play();
    Receiver r;
    e.render(nullptr,0,1);
    r.read(e.midiOut);
    e.midiIn.arm(true);
    e.render(nullptr,0,1);
    r.read(e.midiOut);
    CHECK(r.messages == std::vector<Msg>{{0xfa},{0xf8},{0x90,36,116},{0xfc},{0x80,36}});
    e.stop();
    e.play();
    e.render(nullptr,0,1);
    r.messages.clear();
    r.sink.pump(e.midiOut,5000,[&](Msg msg){
        r.messages.push_back(msg);
        if (msg.status == 0x90) e.stop();
    });
    CHECK(r.messages == std::vector<Msg>{{0xfa},{0xf8},{0x90,36,116},{0xfc},{0x80,36}});
}

TEST_CASE("MIDI out rejects invalid pitches and releases a zero velocity step") {
    Out port;
    Receiver r;
    port.route(1);
    port.block(port.epoch(),0,48000,128,1,true,{1,1});
    port.synth(0,0,{0,99,100,true});
    port.synth(0,0,{64,100,100,true});
    port.synth(0,0,{64,0,100,true});
    r.read(port);
    CHECK(r.messages == std::vector<Msg>{{0x90,64,100},{0x80,64}});
}

TEST_CASE("MIDI out absorbs uneven callback arrival and reanchors after a stall") {
    Engine e;
    e.prepare(48000);
    e.midiOut.route(Out::clockBit);
    e.play();
    Time previous = 0;
    int count = 0;
    for (int i = 0; i < 120; ++i) {
        const Time time = 100000 + i*10000 + (i%2 ? 7500 : 0);
        e.render(nullptr,0,480,-1,time);
        Out::Event event;
        while (e.midiOut.pop(~Time{},event)) {
            REQUIRE(event.micros >= time);
            if (event.data.status != 0xf8) continue;
            if (count) {
                CHECK(event.micros-previous >= 20600);
                CHECK(event.micros-previous <= 21000);
            }
            previous = event.micros;
            ++count;
        }
    }
    CHECK(count == 58);
    e.render(nullptr,0,1500,-1,3000000);
    Out::Event event;
    REQUIRE(e.midiOut.pop(~Time{},event));
    CHECK(event.micros >= 3010000);
    CHECK(event.micros < 3040000);
}
