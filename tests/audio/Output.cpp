#include "audio/Engine.h"
#include <memory>
#include "midi/Split.h"
#include "midi/Worker.h"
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
void configureDual(Out& output, unsigned selection, const midi::Routing& routing, const midi::Split& split) {
    const midi::PortMap map(routing,split);
    output.route(selection,routing,map.destination(routing.offsetMs()));
}
void emptyAcid(Engine& e) {
    for (auto& synth : e.bass)
        synth.pattern.loadStarter({});
}
}

TEST_CASE("MIDI out stays opt-in, follows straight clock at uneven block sizes and ignores swing") {
    for (int rate : {44100,48000,96000}) {
        auto eStorage = std::make_unique<Engine>();
        Engine& e = *eStorage;
        e.prepare(rate);
        e.setTempo(137);
        e.swing.store(68);
        e.play();
        e.render(nullptr,0,100);
        Out::Event event;
        CHECK_FALSE(e.midiOut.pop(~Time{},event));
        e.stop();
        e.midiOut.route(Out::clockBit,{});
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
    auto eStorage = std::make_unique<Engine>();
    Engine& e = *eStorage;
    e.prepare(48000);
    e.midiOut.route(1,{});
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
    auto eStorage = std::make_unique<Engine>();
    Engine& e = *eStorage;
    emptyAcid(e);
    e.bass[1].toggle();
    e.prepare(48000);
    e.midiOut.route(2,{});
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
    auto eStorage = std::make_unique<Engine>();
    Engine& e = *eStorage;
    e.prepare(48000);
    e.midiOut.route(3|Out::clockBit,{});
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
    auto eStorage = std::make_unique<Engine>();
    Engine& e = *eStorage;
    e.prepare(48000);
    e.midiOut.route(12,{});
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
    auto eStorage = std::make_unique<Engine>();
    Engine& e = *eStorage;
    e.prepare(48000);
    e.midiOut.route(31,{});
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
    port.route(31,{});
    port.block(port.epoch(),0,48000,128,15,true,{1,1});
    port.frame(0,120,false);
    port.synth(0,0,{42,100,100,true});
    r.read(port);
    for (unsigned i = 0; i <= Out::capacity; ++i) port.drum(2,0,110);
    CHECK(port.overloaded());
    r.read(port);
    CHECK(r.messages == std::vector<Msg>{{0xfa},{0xf8},{0x90,42,100},{0xfc},{0x80,42}});
    port.route(1,{});
    port.block(port.epoch(),10,48000,128,15,true,{1,1});
    port.synth(0,0,{48,80,100,true});
    port.route(0,{});
    r.read(port);
    CHECK(r.messages.size() == 5);
    CHECK_FALSE(port.overloaded());
}

TEST_CASE("MIDI out stops on direct sync changes and cancellation during device send") {
    auto eStorage = std::make_unique<Engine>();
    Engine& e = *eStorage;
    e.prepare(48000);
    e.midiOut.route(1|Out::clockBit,{});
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
    port.route(1,{});
    port.block(port.epoch(),0,48000,128,1,true,{1,1});
    port.synth(0,0,{0,99,100,true});
    port.synth(0,0,{64,100,100,true});
    port.synth(0,0,{64,0,100,true});
    r.read(port);
    CHECK(r.messages == std::vector<Msg>{{0x90,64,100},{0x80,64}});
}

TEST_CASE("MIDI out absorbs uneven callback arrival and reanchors after a stall") {
    auto eStorage = std::make_unique<Engine>();
    Engine& e = *eStorage;
    e.prepare(48000);
    e.midiOut.route(Out::clockBit,{});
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

TEST_CASE("Live MIDI channel edits swap occupied slots and never change file channels") {
    midi::Routing setup;
    for (int i = 0; i < 4; ++i) CHECK(setup.channel(i) == midi::channels[i]);
    setup.assign(0,11);
    setup.assign(1,16);
    setup.assign(2,1);
    setup.assign(3,10);
    setup.assign(-1,4);
    setup.assign(4,4);
    setup.assign(0,0);
    setup.assign(3,17);
    CHECK(setup.channel(0) == 11);
    CHECK(setup.channel(1) == 16);
    CHECK(setup.channel(2) == 1);
    CHECK(setup.channel(3) == 10);
    CHECK(midi::channels[0] == 1);
    for (int track = 0; track < 4; ++track) {
        for (int n = 1; n <= 16; ++n) {
            setup.assign(track,n);
            CHECK(setup.channel(track) == n);
            for (int j = 0; j < track; ++j) CHECK(setup.channel(j) != n);
        }
    }
}

TEST_CASE("Live MIDI maps all four tracks and flushes old channels before a new route") {
    midi::Routing setup;
    setup.assign(0,16);
    setup.assign(1,1);
    setup.assign(2,7);
    setup.assign(3,4);
    Out port;
    Receiver r;
    port.route(Out::all,setup);
    port.block(port.epoch(),0,48000,480,15,true,{1,1});
    port.frame(0,120,false);
    for (int t = 0; t < 2; ++t) port.synth(t,0,{36,90,100,true});
    for (int t = 2; t < 4; ++t) port.drum(t,drums::kick,110);
    r.read(port,10000);
    CHECK(r.messages == std::vector<Msg>{{0x9f,36,90},{0x90,36,90},{0x96,36,110},{0x93,36,110}});
    port.frame(400,120,false);
    port.synth(0,0,{48,100,100,true}); // queued, never delivered
    port.cancel();
    setup.assign(0,3);
    port.route(1,setup);
    port.block(port.epoch(),11000,48000,480,15,true,{1,1});
    port.synth(0,0,{55,80,100,true});
    r.messages.clear();
    r.read(port,11000);
    CHECK(r.messages == std::vector<Msg>{{0x80,36},{0x83,36},{0x86,36},{0x8f,36}});
    r.read(port);
    CHECK(r.messages.back() == Msg{0x92,55,80});
    port.route(0,{});
    r.read(port);
    CHECK(r.messages.back() == Msg{0x82,55});
}

TEST_CASE("MIDI offset shifts Start, clock, note and release equally and clips advances") {
    for (int rate : {44100,48000,96000}) {
        for (int ms : {-100,-4,0,9,130}) {
            midi::Routing setup;
            setup.setOffset(ms);
            CHECK(setup.offsetMs() == std::clamp(ms,-40,100));
            Out port;
            port.route(1|Out::clockBit,setup);
            port.block(port.epoch(),0,rate,rate/100,1,true,{1,1});
            port.frame(0,120,false);
            port.synth(0,0,{60,110,100,true});
            const Time first = ms < -4 ? 1000 : ms > 100 ? 110000 : 10000+ms*1000;
            Receiver r;
            r.read(port,first-1);
            CHECK(r.messages.empty());
            r.read(port,first);
            CHECK(r.messages == std::vector<Msg>{{0xfa},{0xf8},{0x90,60,110}});
            port.block(port.epoch(),10000,rate,37,1,true,{1,1});
            port.frame(23,120,false);
            port.release(0,0);
            const auto deadline = first + 10000 + (23000000+rate/2)/rate;
            r.read(port,deadline-1);
            CHECK(r.messages.size() == 3);
            r.read(port,deadline);
            CHECK(r.messages.back() == Msg{0x80,60});
            port.cancel();
            r.read(port,deadline);
            CHECK(r.messages.back() == Msg{0xfc});
        }
    }
}

TEST_CASE("MIDI offset preserves clock phase across variable blocks, drift and a stall") {
    Out reference, shifted;
    midi::Routing setup;
    setup.setOffset(-40);
    reference.route(Out::clockBit,{});
    shifted.route(Out::clockBit,setup);
    Time now = 0;
    int count = 0;
    for (int i = 0; i < 200; ++i) {
        const int frames = i%2 ? 257 : 480;
        if (i == 80) now += 90000;
        for (auto* p : {&reference,&shifted}) {
            p->block(p->epoch(),now + (i%2 ? 3000 : 0),48000,frames,0,true,{1,1});
            for (int k = 0; k < frames; ++k) p->frame(k,i < 90 ? 137 : 156,false);
        }
        Out::Event a,b;
        while (reference.pop(~Time{},a)) {
            REQUIRE(shifted.pop(~Time{},b));
            CHECK(b.data == a.data);
            CHECK(b.micros + 9000 == a.micros);
            ++count;
        }
        CHECK_FALSE(shifted.pop(~Time{},b));
        now += Time(frames)*1000000/48000;
    }
    CHECK(count > 80);
}

TEST_CASE("Delayed messages cannot leak into a restarted session after Panic or overflow") {
    Out port;
    Receiver r;
    midi::Routing setup;
    setup.assign(2,16);
    setup.setOffset(100);
    port.route(4|Out::clockBit,setup);
    port.block(port.epoch(),0,44100,2048,15,true,{1,1});
    port.frame(0,120,false);
    port.drum(2,drums::kick,90);
    r.read(port,139999);
    CHECK(r.messages.empty());
    port.cancel();
    r.read(port);
    CHECK(r.messages.empty());
    port.block(port.epoch(),10000,44100,32,15,true,{1,1});
    port.frame(0,120,false);
    port.drum(2,drums::kick,120);
    r.read(port,114000);
    for (unsigned i = 0; i < Out::capacity; ++i) port.drum(2,0,110);
    REQUIRE(port.overloaded());
    r.read(port);
    CHECK(r.messages == std::vector<Msg>{{0xfa},{0xf8},{0x9f,36,120},{0xfc},{0x8f,36}});
}

TEST_CASE("Engine restart uses the new MIDI map and releases the previous destination") {
    auto eStorage = std::make_unique<Engine>();
    Engine& e = *eStorage;
    Receiver r;
    e.prepare(48000);
    midi::Routing setup;
    setup.assign(0,16);
    e.midiOut.route(1,setup);
    e.play();
    e.render(nullptr,0,480);
    r.read(e.midiOut);
    e.stop();
    setup.assign(0,10);
    setup.setOffset(25);
    e.midiOut.route(1,setup);
    e.play();
    e.render(nullptr,0,480,-1,10000);
    r.read(e.midiOut,44999);
    CHECK(r.messages == std::vector<Msg>{{0x9f,36,116},{0x8f,36}});
    r.read(e.midiOut,45000);
    CHECK(r.messages.back() == Msg{0x99,36,116});
    e.stop();
    r.read(e.midiOut);
    CHECK(r.messages.back() == Msg{0x89,36});
}

TEST_CASE("Sub-200 microsecond blocks retain fractional MIDI drift correction") {
    Out port;
    port.route(1,{});
    for (int i = 0; i <= 100; ++i)
        port.block(port.epoch(),Time(i)*100 + (i ? 1000 : 0),96000,8,1,true,{1,1});
    port.synth(0,0,{50,100,100,true});
    Out::Event event;
    REQUIRE(port.pop(~Time{},event));
    // 4000 us lookahead + 800 frames at 96 kHz + floor(808 frames / 200) us.
    CHECK(event.micros == 4000 + 8333 + 42);
    port.block(port.epoch(),0,0,8,1,true,{1,1});
    CHECK_FALSE(port.enabled());
}

TEST_CASE("Two MIDI outputs follow tracks across channel swaps and choose clock separately") {
    midi::Routing routes;
    routes.assign(0,16);
    routes.assign(2,2);
    const midi::PortMap single;
    for (unsigned tracks = 0; tracks <= 15; ++tracks) {
        for (unsigned clock = 1; clock <= 3; ++clock) {
            midi::Split split{tracks,clock};
            REQUIRE(split.valid());
            midi::PortMap map(routes,split);
            for (int i = 0; i < 4; ++i)
                for (int status : {0x80,0x90}) {
                    Msg msg{status+routes.channel(i)-1,45,92};
                    CHECK(map.destinations(msg) == ((tracks & (1u<<i)) ? 2u : 1u));
                    CHECK(single.destinations(msg) == 1);
                }
            for (int status : {0xfa,0xf8,0xfc}) {
                CHECK(map.destinations({status}) == clock);
                CHECK(single.destinations({status}) == 1);
            }
        }
    }
    CHECK_FALSE((midi::Split{16,1}.valid()));
    CHECK_FALSE((midi::Split{0,0}.valid()));
    CHECK_FALSE((midi::Split{0,4}.valid()));
}

TEST_CASE("Split MIDI flushes delivered notes on the old ports before a new map takes over") {
    Out output;
    midi::Routing routing;
    routing.setOffset(100);
    output.route(Out::all|Out::clockBit,routing);
    midi::PortMap map(routing,{12,3});
    midi::Sender sender;
    std::vector<Msg> a,b;
    auto deliver = [&](Msg m) {
        if (map.destinations(m)&1) a.push_back(m);
        if (map.destinations(m)&2) b.push_back(m);
    };
    auto play = [&] {
        output.block(output.epoch(),0,48000,480,15,true,{1,1});
        output.frame(0,120,false);
        output.synth(0,0,{55,98,100,true});
        output.drum(2,drums::kick,101);
        output.frame(120,120,false);
        output.drum(3,drums::snare,107);
        sender.pump(output,110000,deliver);
    };
    play();
    routing.assign(0,10);
    output.route(0,{});
    sender.flush(deliver);
    CHECK(a == std::vector<Msg>{{0xfa},{0xf8},{0x90,55,98},{0xfc},{0x80,55}});
    CHECK(b == std::vector<Msg>{{0xfa},{0xf8},{0x99,36,101},{0xfc},{0x89,36}});
    a.clear();
    b.clear();
    map = midi::PortMap(routing,{12,2});
    output.route(Out::all|Out::clockBit,routing);
    play();
    output.cancel();
    sender.pump(output,~Time{},deliver);
    CHECK(a == std::vector<Msg>{{0x99,55,98},{0x89,55}});
    CHECK(b == std::vector<Msg>{{0xfa},{0xf8},{0x90,36,101},{0xfc},{0x80,36}});
    a.clear();
    b.clear();
    output.route(Out::all,routing);
    play();
    for (unsigned i = 0; i < Out::capacity; ++i) output.drum(2,0,110);
    REQUIRE(output.overloaded());
    sender.pump(output,~Time{},deliver);
    CHECK(a == std::vector<Msg>{{0x99,55,98},{0x89,55}});
    CHECK(b == std::vector<Msg>{{0x90,36,101},{0x80,36}});
}

TEST_CASE("A swap within one output releases the old wire channel without restarting the sender") {
    Out output;
    midi::Routing routing;
    const midi::PortMap original(routing,{3,1});
    output.route(1,routing);
    output.block(output.epoch(),0,48000,480,15,true,{1,1});
    output.synth(0,0,{55,98,100,true});
    Receiver r;
    r.read(output);
    routing.assign(0,2);
    const midi::PortMap changed(routing,{3,1});
    CHECK(original == changed);
    output.route(1,routing);
    output.block(output.epoch(),10000,48000,480,15,true,{1,1});
    output.synth(0,0,{55,98,100,true});
    r.read(output);
    output.cancel();
    r.read(output);
    CHECK(r.messages == std::vector<Msg>{{0x90,55,98},{0x80,55},{0x91,55,98},{0x81,55}});
    for (auto msg : r.messages) CHECK(changed.destinations(msg) == 2);
}

namespace {
struct WirePair {
    std::array<std::vector<Msg>,2> streams;
    void operator()(unsigned mask, Msg message) {
        for (unsigned i = 0; i < 2; ++i)
            if (mask & (1u<<i)) streams[i].push_back(message);
    }
};
struct DualReceiver {
    midi::PortMap map;
    midi::PortChannel first, second;
    WirePair pair;
    DualReceiver(Out& output, midi::PortMap routingMap)
        : map(routingMap),
          first(output.queue(0),map,0),
          second(output.queue(1),map,1) {}
    void pump(Time now) {
        first.pump(now,[&](Msg message) { pair(1,message); });
        second.pump(now,[&](Msg message) { pair(2,message); });
    }
};
}

TEST_CASE("Independent output deadlines use each offset and the actual first block") {
    CHECK_FALSE((midi::Split{12,3,101}.valid()));
    CHECK_FALSE((midi::Split{12,3,-41}.valid()));
    for (int rate : {44100,48000,96000}) for (int frames : {37,513,4096}) {
        for (int a : {-40,0,100}) for (int b : {-40,-3,25,100}) {
            Out port;
            midi::Routing routing;
            routing.setOffset(a);
            configureDual(port,31,routing,{12,3,b});
            DualReceiver receiver(port,midi::PortMap(routing,{12,3,b}));
            auto& pair = receiver.pair;
            port.block(port.epoch(),1000000,rate,frames,15,true,{1,1});
            port.frame(0,120,false);
            port.synth(0,0,{55,98,100,true});
            port.drum(2,drums::kick,101);
            const int base = std::clamp(int(Time(frames)*1000000/rate),4000,40000);
            auto first = Time(1000000 + std::max(1000,base+a*1000));
            auto second = Time(1000000 + std::max(1000,base+b*1000));
            const auto early = std::min(first,second), late = std::max(first,second);
            receiver.pump(early-1);
            CHECK(pair.streams[0].empty());
            CHECK(pair.streams[1].empty());
            receiver.pump(early);
            CHECK(pair.streams[0].size() == (first == early ? 3 : 0));
            CHECK(pair.streams[1].size() == (second == early ? 3 : 0));
            receiver.pump(late);
            CHECK(pair.streams[0] == std::vector<Msg>{{0xfa},{0xf8},{0x90,55,98}});
            CHECK(pair.streams[1] == std::vector<Msg>{{0xfa},{0xf8},{0x99,36,101}});
            const Time span = Time(frames)*1000000/rate;
            port.block(port.epoch(),1000000+span,rate,73,15,true,{1,1});
            port.frame(17,120,false);
            port.release(0,0);
            port.release(2,drums::kick);
            const auto gap = span + (17000000+rate/2)/rate;
            receiver.pump(early+gap-1);
            for (auto& side : pair.streams) CHECK(side.size() == 3);
            receiver.pump(early+gap);
            CHECK(pair.streams[0].size() == (first == early ? 4 : 3));
            CHECK(pair.streams[1].size() == (second == early ? 4 : 3));
            receiver.pump(late+gap);
            CHECK(pair.streams[0].back() == Msg{0x80,55});
            CHECK(pair.streams[1].back() == Msg{0x89,36});
        }
    }
}

TEST_CASE("Panic cancels the later port before its Start and flushes only delivered notes") {
    for (int a : {0,90}) {
        Out port;
        midi::Routing routing;
        routing.setOffset(a);
        configureDual(port,31,routing,{12,3,90-a});
        DualReceiver receiver(port,midi::PortMap(routing,{12,3,90-a}));
        auto& pair = receiver.pair;
        port.block(port.epoch(),0,48000,480,15,true,{1,1});
        port.frame(0,120,false);
        port.synth(0,0,{55,98,100,true});
        port.drum(2,drums::kick,101);
        receiver.pump(10000);
        port.cancel();
        receiver.pump(~Time{});
        CHECK(pair.streams[a ? 0 : 1].empty());
        auto& live = pair.streams[a ? 1 : 0];
        REQUIRE(live.size()==5);
        CHECK(live[3]==Msg{0xfc});
        CHECK(live[4]==(a ? Msg{0x89,36} : Msg{0x80,55}));
        Out::Event event;
        CHECK_FALSE(port.pop(~Time{},event));
    }
}

TEST_CASE("Independent MIDI cursors wrap without clock drift or duplicates") {
    Out port;
    midi::Routing routing;
    routing.setOffset(35);
    configureDual(port,31,routing,{12,3,-2});
    DualReceiver receiver(port,midi::PortMap(routing,{12,3,-2}));
    auto& pair = receiver.pair;
    for (int block=0; block<3000; ++block) {
        const Time now = Time(block)*10000;
        port.block(port.epoch(),now,48000,480,15,true,{1,1});
        port.frame(0,120,false);
        port.synth(0,0,{55,98,100,true});
        port.drum(2,drums::kick,101);
        for (int frame=1; frame<480; ++frame) port.frame(frame,120,false);
        receiver.pump(now+9000);
        REQUIRE_FALSE(port.overloaded());
    }
    receiver.pump(~Time{});
    port.cancel();
    receiver.pump(~Time{});
    for (const auto& events : pair.streams) {
        CHECK(std::count(events.begin(),events.end(),Msg{0xf8}) == 1440);
        CHECK(std::count(events.begin(),events.end(),Msg{0xfa}) == 1);
        CHECK(std::count(events.begin(),events.end(),Msg{0xfc}) == 1);
        CHECK(events.size()==7442);
    }
}

TEST_CASE("Overflow on one output stops only that output and keeps the other") {
    Out port;
    midi::Routing routing;
    configureDual(port,31,routing,{12,3,100});
    DualReceiver receiver(port,midi::PortMap(routing,{12,3,100}));
    auto& pair = receiver.pair;
    port.block(port.epoch(),0,48000,480,15,true,{1,1});
    port.frame(0,120,false);
    port.synth(0,0,{55,98,100,true});
    receiver.pump(10000);
    CHECK(pair.streams[0] == std::vector<Msg>{{0xfa},{0xf8},{0x90,55,98}});
    for (unsigned i=0; i<Out::capacity; ++i) port.drum(2,0,110);
    REQUIRE(port.overloaded());
    CHECK(port.overloaded(1));
    CHECK_FALSE(port.overloaded(0));
    receiver.pump(~Time{});
    CHECK(pair.streams[0] == std::vector<Msg>{{0xfa},{0xf8},{0x90,55,98}});
    CHECK(pair.streams[1].empty());
    // The healthy port keeps receiving new events in the same generation.
    port.block(port.epoch(),10000,48000,480,15,true,{1,1});
    port.synth(0,0,{60,80,100,true});
    receiver.pump(20000);
    CHECK(pair.streams[0].back() == Msg{0x90,60,80});
    CHECK(pair.streams[1].empty());
}
