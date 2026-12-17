#include "audio/Engine.h"
#include "midi/Output.h"
#include "midi/Ports.h"
#include "midi/Split.h"
#include "midi/Worker.h"
#include <doctest/doctest.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using namespace fb;
using namespace std::chrono_literals;

namespace {
midi::Output::Time steadyClockMicros() noexcept {
    using namespace std::chrono;
    return midi::Output::Time(duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count());
}
using SteadyClock = std::chrono::steady_clock;
using Msg = midi::Output::Message;
using Time = midi::Output::Time;
constexpr int testRate = 48000;
constexpr int testFrames = 480;

midi::DeviceInfo deviceInfo(const char* id, const char* name) {
    return {id,name};
}

struct FakeDeviceState {
    std::mutex mutex;
    std::condition_variable cv;
    std::vector<Msg> sent;
    std::vector<Time> sentAt;
    int opens{};
    int closes{};
    int blockAt{-1};
    bool entered{};
    bool released{};

    void setBlockOnNext() {
        std::lock_guard lock(mutex);
        blockAt = int(sent.size());
        entered = false;
        released = false;
    }
    bool waitEntered(std::chrono::milliseconds limit = 2000ms) {
        std::unique_lock lock(mutex);
        return cv.wait_for(lock,limit,[&] { return entered; });
    }
    void release() {
        {
            std::lock_guard lock(mutex);
            released = true;
        }
        cv.notify_all();
    }
    std::vector<Msg> snapshot() {
        std::lock_guard lock(mutex);
        return sent;
    }
    std::vector<Time> times() {
        std::lock_guard lock(mutex);
        return sentAt;
    }
    int openCount() {
        std::lock_guard lock(mutex);
        return opens;
    }
    int closeCount() {
        std::lock_guard lock(mutex);
        return closes;
    }
};

struct FakeDevice final : midi::OutputDevice {
    explicit FakeDevice(std::shared_ptr<FakeDeviceState> deviceState)
        : shared(std::move(deviceState)) {
        std::lock_guard lock(shared->mutex);
        ++shared->opens;
    }
    ~FakeDevice() override {
        {
            std::lock_guard lock(shared->mutex);
            ++shared->closes;
        }
        shared->cv.notify_all();
    }
    void send(const Msg& message) override {
        std::unique_lock lock(shared->mutex);
        const int index = int(shared->sent.size());
        shared->sent.push_back(message);
        shared->sentAt.push_back(steadyClockMicros());
        if (shared->blockAt == index) {
            shared->entered = true;
            shared->cv.notify_all();
            shared->cv.wait(lock,[&] { return shared->released; });
        }
    }
    std::shared_ptr<FakeDeviceState> shared;
};

struct FakeFactory final : midi::DeviceFactory {
    struct Entry {
        midi::DeviceInfo info;
        std::shared_ptr<FakeDeviceState> state;
        bool online{true};
    };
    std::vector<Entry> devices;
    std::vector<std::string> openCalls;

    FakeFactory& add(const char* id, const char* name) {
        devices.push_back({deviceInfo(id,name),std::make_shared<FakeDeviceState>(),true});
        return *this;
    }
    std::shared_ptr<FakeDeviceState> state(const char* id) {
        for (const auto& entry : devices)
            if (entry.info.id == id) return entry.state;
        return {};
    }
    void setOnline(const char* id, bool value) {
        for (auto& entry : devices)
            if (entry.info.id == id) entry.online = value;
    }
    std::vector<midi::DeviceInfo> available() override {
        std::vector<midi::DeviceInfo> result;
        for (const auto& entry : devices)
            if (entry.online) result.push_back(entry.info);
        return result;
    }
    std::unique_ptr<midi::OutputDevice> open(const midi::DeviceInfo& wanted) override {
        openCalls.push_back(wanted.id);
        for (const auto& entry : devices)
            if (entry.online && entry.info == wanted)
                return std::make_unique<FakeDevice>(entry.state);
        return {};
    }
};

// A healthy worker must finish within this even on a slow shared CI machine.
// Blocked fake devices never return by themselves, so the upper limits below
// only have to separate one bounded wait from none, or from two.
constexpr auto stopLimit = 600ms;
constexpr auto boundedLimit = 2500ms;

struct Rig {
    midi::Output output;
    FakeFactory factory;
    midi::Ports ports;
    explicit Rig(std::chrono::milliseconds bound = stopLimit)
        : ports(output,factory,steadyClockMicros,bound) {}
};

template<class Predicate>
bool waitFor(Predicate predicate, std::chrono::milliseconds limit = 3000ms) {
    const auto deadline = SteadyClock::now() + limit;
    while (SteadyClock::now() < deadline) {
        if (predicate()) return true;
        std::this_thread::sleep_for(1ms);
    }
    return predicate();
}

void emitAll(midi::Output& output, Time micros, int bpm = 180, unsigned trackMask = 15u) {
    output.block(output.epoch(),micros,testRate,testFrames,15,true,{1,1});
    for (int frame = 0; frame < testFrames; ++frame) output.frame(frame,bpm,false);
    if (trackMask & 1u) output.synth(0,0,{55,98,100,true});
    if (trackMask & 4u) output.drum(2,drums::kick,101);
}

void openDual(Rig& rig, std::shared_ptr<FakeDeviceState>& first,
              std::shared_ptr<FakeDeviceState>& second,
              midi::DeviceInfo& firstInfo, midi::DeviceInfo& secondInfo,
              midi::Routing& routing) {
    rig.factory.add("dev1","First Device").add("dev2","Second Device");
    first = rig.factory.state("dev1");
    second = rig.factory.state("dev2");
    firstInfo = deviceInfo("dev1","First Device");
    secondInfo = deviceInfo("dev2","Second Device");
    const unsigned selection = midi::Output::all | midi::Output::clockBit;
    REQUIRE(rig.ports.open(firstInfo,selection,routing));
    REQUIRE(rig.ports.setSplit(&secondInfo,{12,3},selection,routing));
}

const std::vector<Msg> initialFirst{{0xfa},{0xf8},{0x90,55,98}};
const std::vector<Msg> initialSecond{{0xfa},{0xf8},{0x99,36,101}};
const std::vector<Msg> firstRelease{{0xfc},{0x80,55}};
const std::vector<Msg> secondRelease{{0xfc},{0x89,36}};
const std::vector<Msg> secondBlockedRelease{{0xfc},{0x89,36},{0x89,38}};

std::vector<Msg> tail(const std::vector<Msg>& source, size_t count) {
    if (source.size() <= count) return source;
    return {source.end()-std::ptrdiff_t(count),source.end()};
}
} // namespace

TEST_CASE("A stalled output does not delay clock or notes on the other output") {
    for (unsigned blockedPort = 0; blockedPort < 2; ++blockedPort) {
        Rig rig;
        std::shared_ptr<FakeDeviceState> first, second;
        midi::DeviceInfo firstInfo, secondInfo;
        midi::Routing routing;
        openDual(rig,first,second,firstInfo,secondInfo,routing);
        const midi::Split split{12,3};
        midi::Output reference;
        const unsigned selection = midi::Output::all | midi::Output::clockBit;
        reference.route(selection,routing,midi::PortMap(routing,split).destination(routing.offsetMs()));

        auto& blocked = blockedPort == 0 ? *first : *second;
        auto healthy = blockedPort == 0 ? second : first;
        const unsigned healthyPort = 1 - blockedPort;
        {
            std::lock_guard lock(blocked.mutex);
            blocked.blockAt = 0;
            blocked.entered = false;
            blocked.released = false;
        }

        struct Expected {
            Time deadline{};
            Msg message;
        };
        std::array<std::vector<Expected>,2> expected;
        const Time start = steadyClockMicros() + 1000;
        constexpr int blocks = 24;
        for (int block = 0; block < blocks; ++block) {
            const Time micros = start + Time(block)*10000;
            auto emit = [&](midi::Output& output) {
                output.block(output.epoch(),micros,testRate,testFrames,15,true,{1,1});
                for (int frame = 0; frame < testFrames; ++frame) output.frame(frame,240,false);
                if (block % 2 == 0) {
                    output.synth(0,0,{55 + (block/2) % 4,98,100,true});
                    output.drum(2,drums::kick,101);
                }
            };
            emit(rig.output);
            emit(reference);
            for (unsigned port = 0; port < 2; ++port) {
                midi::Output::Event event;
                while (reference.pop(port,~Time{},event))
                    expected[port].push_back({event.micros,event.data});
            }
        }
        REQUIRE(blocked.waitEntered());
        REQUIRE(waitFor([&] { return healthy->snapshot().size() == expected[healthyPort].size(); }));
        const auto actual = healthy->snapshot();
        const auto actualTimes = healthy->times();
        REQUIRE(actual.size() == expected[healthyPort].size());
        constexpr Time latenessLimit = 1000000; // 1 s, generous for slow CI and sanitizers
        for (size_t i = 0; i < actual.size(); ++i) {
            CHECK(actual[i] == expected[healthyPort][i].message);
            CHECK(actualTimes[i] >= expected[healthyPort][i].deadline);
            CHECK(actualTimes[i] - expected[healthyPort][i].deadline <= latenessLimit);
        }
        blocked.release();
        REQUIRE(waitFor([&] { return blocked.snapshot().size() == expected[blockedPort].size(); }));
        const auto blockedActual = blocked.snapshot();
        REQUIRE(blockedActual.size() == expected[blockedPort].size());
        for (size_t i = 0; i < blockedActual.size(); ++i)
            CHECK(blockedActual[i] == expected[blockedPort][i].message);
        rig.ports.close();
        CHECK(first->closeCount() == 1);
        CHECK(second->closeCount() == 1);
    }
}

TEST_CASE("Stop and Panic release the healthy output while the other is blocked") {
    for (int mode = 0; mode < 2; ++mode) {
        auto engine = std::make_unique<Engine>();
        engine->prepare(testRate);
        FakeFactory factory;
        factory.add("dev1","First Device").add("dev2","Second Device");
        auto first = factory.state("dev1");
        auto second = factory.state("dev2");
        midi::Ports ports(engine->midiOut,factory,steadyClockMicros,stopLimit);
        midi::Routing routing;
        const unsigned selection = midi::Output::all | midi::Output::clockBit;
        const auto firstInfo = deviceInfo("dev1","First Device");
        auto secondInfo = deviceInfo("dev2","Second Device");
        REQUIRE(ports.open(firstInfo,selection,routing));
        REQUIRE(ports.setSplit(&secondInfo,{12,3},selection,routing));
        emitAll(engine->midiOut,steadyClockMicros()-40000,120);
        REQUIRE(waitFor([&] {
            return first->snapshot().size() == 3 && second->snapshot().size() == 3;
        }));
        CHECK(first->snapshot() == initialFirst);
        CHECK(second->snapshot() == initialSecond);
        second->setBlockOnNext();
        engine->midiOut.drum(2,drums::snare,90);
        REQUIRE(second->waitEntered());
        REQUIRE(first->snapshot().size() == 3);
        const auto begin = SteadyClock::now();
        if (mode == 0) engine->stop();
        else engine->midiOut.cancel();
        REQUIRE(waitFor([&] { return first->snapshot().size() >= 5; }, 2000ms));
        const auto elapsed = SteadyClock::now() - begin;
        CHECK(elapsed < 1500ms);
        const auto after = first->snapshot();
        REQUIRE(after.size() == 5);
        CHECK(tail(after,2) == firstRelease);
        second->release();
        REQUIRE(waitFor([&] { return second->snapshot().size() >= 7; }, 2000ms));
        const auto blocked = second->snapshot();
        REQUIRE(blocked.size() == 7);
        CHECK(blocked[3] == Msg{0x99,38,90});
        CHECK(tail(blocked,3) == secondBlockedRelease);
        ports.close();
        CHECK(first->closeCount() == 1);
        CHECK(second->closeCount() == 1);
    }
}

TEST_CASE("Route changes return within the bound and release the healthy output") {
    SUBCASE("same destination map") {
        Rig rig;
        std::shared_ptr<FakeDeviceState> first, second;
        midi::DeviceInfo firstInfo, secondInfo;
        midi::Routing routing;
        openDual(rig,first,second,firstInfo,secondInfo,routing);
        const unsigned selection = midi::Output::all | midi::Output::clockBit;
        emitAll(rig.output,steadyClockMicros()-40000,120);
        REQUIRE(waitFor([&] { return first->snapshot().size() == 3 && second->snapshot().size() == 3; }));
        second->setBlockOnNext();
        rig.output.drum(2,drums::snare,90);
        REQUIRE(second->waitEntered());
        midi::Routing shifted = routing;
        shifted.setOffset(25);
        const auto begin = SteadyClock::now();
        CHECK(rig.ports.route(selection,shifted));
        const auto elapsed = SteadyClock::now() - begin;
        CHECK(elapsed < stopLimit); // unchanged map: no wait for the blocked worker
        REQUIRE(waitFor([&] { return first->snapshot().size() >= 5; }, 2000ms));
        CHECK(tail(first->snapshot(),2) == firstRelease);
        second->release();
        REQUIRE(waitFor([&] { return second->snapshot().size() >= 7; }, 2000ms));
        rig.ports.close();
        CHECK(first->closeCount() == 1);
        CHECK(second->closeCount() == 1);
    }
    SUBCASE("changed destination map") {
        Rig rig;
        std::shared_ptr<FakeDeviceState> first, second;
        midi::DeviceInfo firstInfo, secondInfo;
        midi::Routing routing;
        openDual(rig,first,second,firstInfo,secondInfo,routing);
        const unsigned selection = midi::Output::all | midi::Output::clockBit;
        emitAll(rig.output,steadyClockMicros()-40000,120);
        REQUIRE(waitFor([&] { return first->snapshot().size() == 3 && second->snapshot().size() == 3; }));
        second->setBlockOnNext();
        rig.output.drum(2,drums::snare,90);
        REQUIRE(second->waitEntered());
        midi::Routing changed = routing;
        changed.assign(2,13);
        const auto begin = SteadyClock::now();
        CHECK_FALSE(rig.ports.route(selection,changed));
        const auto elapsed = SteadyClock::now() - begin;
        CHECK(elapsed < boundedLimit);
        CHECK_FALSE(rig.ports.connected());
        CHECK(tail(first->snapshot(),2) == firstRelease);
        CHECK(first->closeCount() == 1);
        CHECK(rig.ports.takeError().find("MIDI output 2 (Second Device) stopped responding") != std::string::npos);
        second->release();
        REQUIRE(waitFor([&] { return second->closeCount() == 1; }, 2000ms));
        CHECK(tail(second->snapshot(),3) == secondBlockedRelease);
    }
}

TEST_CASE("Replacing the blocked second device returns within the bound") {
    Rig rig;
    std::shared_ptr<FakeDeviceState> first, second;
    midi::DeviceInfo firstInfo, secondInfo;
    midi::Routing routing;
    openDual(rig,first,second,firstInfo,secondInfo,routing);
    rig.factory.add("dev3","Third Device");
    auto third = rig.factory.state("dev3");
    const auto thirdInfo = deviceInfo("dev3","Third Device");
    const unsigned selection = midi::Output::all | midi::Output::clockBit;
    emitAll(rig.output,steadyClockMicros()-40000,120);
    REQUIRE(waitFor([&] { return first->snapshot().size() == 3 && second->snapshot().size() == 3; }));
    second->setBlockOnNext();
    rig.output.drum(2,drums::snare,90);
    REQUIRE(second->waitEntered());
    const auto begin = SteadyClock::now();
    REQUIRE(rig.ports.setSplit(&thirdInfo,{12,3},selection,routing));
    const auto elapsed = SteadyClock::now() - begin;
    CHECK(elapsed < boundedLimit);
    REQUIRE(waitFor([&] { return first->snapshot().size() >= 5; }, 2000ms));
    CHECK(tail(first->snapshot(),2) == firstRelease);
    CHECK(first->closeCount() == 0);
    CHECK(second->closeCount() == 0);
    CHECK(third->openCount() == 1);
    CHECK(third->snapshot().empty());
    CHECK(rig.ports.takeError().find("MIDI output 2 (Second Device) stopped responding") != std::string::npos);
    emitAll(rig.output,steadyClockMicros()-40000,120);
    REQUIRE(waitFor([&] { return first->snapshot().size() >= 8 && third->snapshot().size() == 3; }));
    CHECK(tail(first->snapshot(),3) == initialFirst);
    CHECK(third->snapshot() == initialSecond);
    second->release();
    REQUIRE(waitFor([&] { return second->closeCount() == 1; }, 2000ms));
    const auto oldSecond = second->snapshot();
    REQUIRE(oldSecond.size() == 7);
    CHECK(oldSecond[3] == Msg{0x99,38,90});
    CHECK(tail(oldSecond,3) == secondBlockedRelease);
    for (const auto& message : oldSecond)
        CHECK((message.status < 0xf0 ? (message.status & 15) : 9) == 9);
    CHECK(third->snapshot() == initialSecond);
    rig.ports.close();
    CHECK(first->closeCount() == 1);
    CHECK(third->closeCount() == 1);
}

TEST_CASE("Closing with a blocked output is bounded and leaves a new pair untouched") {
    Rig rig;
    std::shared_ptr<FakeDeviceState> first, second;
    midi::DeviceInfo firstInfo, secondInfo;
    midi::Routing routing;
    openDual(rig,first,second,firstInfo,secondInfo,routing);
    rig.factory.add("dev3","Third Device").add("dev4","Fourth Device");
    auto third = rig.factory.state("dev3");
    auto fourth = rig.factory.state("dev4");
    const auto thirdInfo = deviceInfo("dev3","Third Device");
    const auto fourthInfo = deviceInfo("dev4","Fourth Device");
    const unsigned selection = midi::Output::all | midi::Output::clockBit;
    emitAll(rig.output,steadyClockMicros()-40000,120);
    REQUIRE(waitFor([&] { return first->snapshot().size() == 3 && second->snapshot().size() == 3; }));
    second->setBlockOnNext();
    rig.output.drum(2,drums::snare,90);
    REQUIRE(second->waitEntered());
    const auto begin = SteadyClock::now();
    const std::array queues{rig.output.queue(0),rig.output.queue(1)};
    rig.ports.close();
    const auto elapsed = SteadyClock::now() - begin;
    // Only the abandoned worker keeps its old queue.
    CHECK(rig.output.queue(0) == queues[0]);
    CHECK(rig.output.queue(1) != queues[1]);
    CHECK(elapsed < boundedLimit);
    CHECK_FALSE(rig.ports.connected());
    CHECK(first->closeCount() == 1);
    CHECK(second->closeCount() == 0);
    CHECK(tail(first->snapshot(),2) == firstRelease);
    const auto problem = rig.ports.takeError();
    CHECK(problem.find("MIDI output 2 (Second Device) stopped responding") != std::string::npos);
    // A fresh pair uses new queues and devices while the old worker is still stuck.
    REQUIRE(rig.ports.open(thirdInfo,selection,routing));
    REQUIRE(rig.ports.setSplit(&fourthInfo,{12,3},selection,routing));
    emitAll(rig.output,steadyClockMicros()-40000,120);
    REQUIRE(waitFor([&] { return third->snapshot().size() == 3 && fourth->snapshot().size() == 3; }));
    CHECK(third->snapshot() == initialFirst);
    CHECK(fourth->snapshot() == initialSecond);
    second->release();
    REQUIRE(waitFor([&] { return second->closeCount() == 1; }, 2000ms));
    const auto oldSecond = second->snapshot();
    REQUIRE(oldSecond.size() == 7);
    CHECK(oldSecond[3] == Msg{0x99,38,90});
    CHECK(tail(oldSecond,3) == secondBlockedRelease);
    for (const auto& message : oldSecond)
        CHECK((message.status < 0xf0 ? (message.status & 15) : 9) == 9);
    CHECK(third->snapshot() == initialFirst);
    CHECK(fourth->snapshot() == initialSecond);
    CHECK(second->closeCount() == 1);
    CHECK(first->closeCount() == 1);
    rig.ports.close();
    CHECK(third->closeCount() == 1);
    CHECK(fourth->closeCount() == 1);
    CHECK(second->closeCount() == 1);
    CHECK(first->closeCount() == 1);
}

TEST_CASE("Overflow on a blocked port leaves the other running for several queue lengths") {
    Rig rig;
    std::shared_ptr<FakeDeviceState> first, second;
    midi::DeviceInfo firstInfo, secondInfo;
    midi::Routing routing;
    openDual(rig,first,second,firstInfo,secondInfo,routing);
    emitAll(rig.output,steadyClockMicros()-40000,120);
    REQUIRE(waitFor([&] { return first->snapshot().size() == 3 && second->snapshot().size() == 3; }));
    second->setBlockOnNext();
    rig.output.drum(2,drums::snare,90);
    REQUIRE(second->waitEntered());
    for (unsigned i = 0; i < midi::Output::capacity + 16; ++i)
        rig.output.drum(2,drums::kick,110);
    REQUIRE(rig.output.overloaded(1));
    CHECK_FALSE(rig.output.overloaded(0));
    CHECK(rig.ports.overloaded() == 2);
    constexpr int batchMessages = 512;
    constexpr int batches = 6;
    for (int batch = 0; batch < batches; ++batch) {
        const auto before = first->snapshot().size();
        for (int i = 0; i < batchMessages/2; ++i)
            rig.output.synth(0,0,{60,100,100,true});
        REQUIRE(waitFor([&] { return first->snapshot().size() == before + batchMessages; }, 2000ms));
        const auto snapshot = first->snapshot();
        const auto slice = std::vector<Msg>(snapshot.begin()+std::ptrdiff_t(before),snapshot.end());
        std::vector<Msg> expected;
        if (batch == 0 && before == 3) {
            expected.push_back(Msg{0x80,55});
            expected.push_back(Msg{0x90,60,100});
            for (int i = 1; i < batchMessages/2; ++i) {
                expected.push_back(Msg{0x80,60});
                expected.push_back(Msg{0x90,60,100});
            }
        } else {
            for (int i = 0; i < batchMessages/2; ++i) {
                expected.push_back(Msg{0x80,60});
                expected.push_back(Msg{0x90,60,100});
            }
        }
        CHECK(slice == expected);
        CHECK_FALSE(rig.output.overloaded(0));
    }
    second->release();
    REQUIRE(waitFor([&] { return second->snapshot().size() >= 7; }, 2000ms));
    const auto failed = second->snapshot();
    REQUIRE(failed.size() == 7);
    CHECK(failed[3] == Msg{0x99,38,90});
    CHECK(tail(failed,3) == secondBlockedRelease);
    rig.ports.close();
    CHECK(first->closeCount() == 1);
    CHECK(second->closeCount() == 1);
}

TEST_CASE("Both blocked ports share one close bound and held devices are refused") {
    constexpr auto bound = stopLimit;
    Rig rig(bound);
    std::shared_ptr<FakeDeviceState> first, second;
    midi::DeviceInfo firstInfo, secondInfo;
    midi::Routing routing;
    openDual(rig,first,second,firstInfo,secondInfo,routing);
    const unsigned selection = midi::Output::all | midi::Output::clockBit;
    emitAll(rig.output,steadyClockMicros()-40000,120);
    REQUIRE(waitFor([&] { return first->snapshot().size() == 3 && second->snapshot().size() == 3; }));
    first->setBlockOnNext();
    second->setBlockOnNext();
    rig.output.synth(0,1,{60,90,100,true});
    rig.output.drum(2,drums::snare,90);
    REQUIRE(first->waitEntered());
    REQUIRE(second->waitEntered());
    const auto begin = SteadyClock::now();
    rig.ports.close();
    const auto elapsed = SteadyClock::now() - begin;
    CHECK(elapsed >= 550ms);
    CHECK(elapsed < 1150ms); // two bounds would take 1200 ms
    CHECK_FALSE(rig.ports.connected());
    CHECK(first->closeCount() == 0);
    CHECK(second->closeCount() == 0);
    const auto problem = rig.ports.takeError();
    CHECK(problem.find("MIDI output 1 (First Device) stopped responding") != std::string::npos);
    CHECK(problem.find("MIDI output 2 (Second Device) stopped responding") != std::string::npos);
    const auto opensBefore = rig.factory.openCalls.size();
    CHECK_FALSE(rig.ports.open(firstInfo,selection,routing));
    CHECK(rig.factory.openCalls.size() == opensBefore);
    const auto busy = rig.ports.takeError();
    CHECK(busy.find("MIDI output 1 (First Device) is still busy after a previous stall") != std::string::npos);
    first->release();
    second->release();
    REQUIRE(waitFor([&] { return first->closeCount() == 1 && second->closeCount() == 1; }, 2000ms));
    CHECK(tail(first->snapshot(),3) == std::vector<Msg>{{0xfc},{0x80,55},{0x80,60}});
    CHECK(tail(second->snapshot(),3) == secondBlockedRelease);
    REQUIRE(rig.ports.open(firstInfo,selection,routing));
    rig.ports.close();
    CHECK(first->closeCount() == 2);
}

TEST_CASE("The abandoned worker limit refuses new devices with a clear error") {
    constexpr auto bound = 60ms;
    Rig rig(bound);
    for (const char* id : {"d1","d2","d3","d4","d5"}) rig.factory.add(id,id);
    const unsigned selection = midi::Output::all | midi::Output::clockBit;
    midi::Routing routing;
    std::array<std::shared_ptr<FakeDeviceState>,5> states;
    for (size_t i = 0; i < states.size(); ++i)
        states[i] = rig.factory.state(rig.factory.devices[i].info.id.c_str());
    for (int pair = 0; pair < 2; ++pair) {
        const auto firstInfo = rig.factory.devices[size_t(pair*2)].info;
        const auto secondInfo = rig.factory.devices[size_t(pair*2+1)].info;
        auto first = states[size_t(pair*2)];
        auto second = states[size_t(pair*2+1)];
        {
            std::lock_guard lock(first->mutex);
            first->blockAt = 0;
        }
        {
            std::lock_guard lock(second->mutex);
            second->blockAt = 0;
        }
        REQUIRE(rig.ports.open(firstInfo,selection,routing));
        REQUIRE(rig.ports.setSplit(&secondInfo,{12,3},selection,routing));
        emitAll(rig.output,steadyClockMicros()-40000,120);
        REQUIRE(first->waitEntered());
        REQUIRE(second->waitEntered());
        rig.ports.close();
    }
    const auto fifthInfo = rig.factory.devices[4].info;
    const auto opensBefore = rig.factory.openCalls.size();
    CHECK_FALSE(rig.ports.open(fifthInfo,selection,routing));
    CHECK(rig.factory.openCalls.size() == opensBefore);
    const auto limit = rig.ports.takeError();
    CHECK(limit.find("MIDI output 1 (d5) not opened: too many MIDI outputs have stopped responding") != std::string::npos);
    for (auto& state : states) state->release();
    REQUIRE(waitFor([&] {
        for (size_t i = 0; i < 4; ++i) if (states[i]->closeCount() != 1) return false;
        return true;
    }, 2000ms));
    REQUIRE(rig.ports.open(fifthInfo,selection,routing));
    rig.ports.close();
    CHECK(states[4]->closeCount() == 1);
}


namespace {
struct ScenarioRecord {
    const char* name;
    std::vector<std::pair<Time,Msg>> first, second;
};

struct EquivalenceScenario {
    const char* name;
    midi::Routing routing;
    bool dual{};
    midi::Split split;
    bool stopMiddle{};
};

void emitScript(midi::Output& output, Time micros) {
    output.block(output.epoch(),micros,testRate,testFrames,15,true,{1,1});
    for (int frame = 0; frame < testFrames; ++frame) output.frame(frame,120,false);
    output.synth(0,0,{55,98,100,true});
    output.synth(1,0,{60,97,100,true});
    output.drum(2,drums::kick,101);
    output.drum(3,drums::snare,102);
}

std::array<std::vector<std::pair<Time,Msg>>,2> runScenario(const EquivalenceScenario& scenario) {
    midi::Output output;
    const unsigned selection = midi::Output::all | midi::Output::clockBit;
    const midi::PortMap map = scenario.dual ? midi::PortMap(scenario.routing,scenario.split) : midi::PortMap{};
    if (scenario.dual) output.route(selection,scenario.routing,map.destination(scenario.routing.offsetMs()));
    else output.route(selection,scenario.routing);
    const auto firstQueue = output.queue(0);
    const auto secondQueue = output.queue(1);
    midi::PortChannel first(firstQueue,map,0);
    midi::PortChannel second(secondQueue,map,1);
    std::array<std::vector<std::pair<Time,Msg>>,2> ports;
    Time recordTime = 0;
    auto recordFirst = [&](Msg message) { ports[0].push_back({recordTime,message}); };
    auto recordSecond = [&](Msg message) { ports[1].push_back({recordTime,message}); };
    auto pumpAt = [&](Time at) {
        recordTime = at;
        first.pump(at,recordFirst);
        if (scenario.dual) second.pump(at,recordSecond);
    };
    auto advanceTo = [&](Time limit) {
        while (true) {
            bool found = false;
            Time next = ~Time{};
            auto consider = [&](const std::shared_ptr<midi::Output::PortQueue>& queue) {
                midi::Output::Event event;
                if (!queue->peek(0,event)) return;
                if (event.micros > limit) return;
                if (!found || event.micros < next) {
                    found = true;
                    next = event.micros;
                }
            };
            consider(firstQueue);
            if (scenario.dual) consider(secondQueue);
            if (!found) break;
            pumpAt(next);
        }
    };
    const Time base = 1000000;
    emitScript(output,base);
    emitScript(output,base+10000);
    if (scenario.stopMiddle) {
        emitScript(output,base+100000);
        advanceTo(base+80000);
        output.cancel();
        pumpAt(base+80000);
    } else {
        advanceTo(~Time{});
    }
    return ports;
}
} // namespace

TEST_CASE("New per-port workers match the old SplitSender output and deadlines") {
const ScenarioRecord scenarioRecords[] = {
  {"one", std::vector<std::pair<Time,Msg>>{{1010000,Msg{250,0,0}}, {1010000,Msg{248,0,0}}, {1019979,Msg{144,55,98}}, {1019979,Msg{145,60,97}}, {1019979,Msg{153,36,101}}, {1019979,Msg{154,38,102}}, {1029979,Msg{128,55,0}}, {1029979,Msg{144,55,98}}, {1029979,Msg{129,60,0}}, {1029979,Msg{145,60,97}}, {1029979,Msg{137,36,0}}, {1029979,Msg{153,36,101}}, {1029979,Msg{138,38,0}}, {1029979,Msg{154,38,102}}}, std::vector<std::pair<Time,Msg>>{}},
  {"linked", std::vector<std::pair<Time,Msg>>{{1010000,Msg{250,0,0}}, {1010000,Msg{248,0,0}}, {1019979,Msg{144,55,98}}, {1019979,Msg{145,60,97}}, {1029979,Msg{128,55,0}}, {1029979,Msg{144,55,98}}, {1029979,Msg{129,60,0}}, {1029979,Msg{145,60,97}}}, std::vector<std::pair<Time,Msg>>{{1010000,Msg{250,0,0}}, {1010000,Msg{248,0,0}}, {1019979,Msg{153,36,101}}, {1019979,Msg{154,38,102}}, {1029979,Msg{137,36,0}}, {1029979,Msg{153,36,101}}, {1029979,Msg{138,38,0}}, {1029979,Msg{154,38,102}}}},
  {"later", std::vector<std::pair<Time,Msg>>{{1010000,Msg{250,0,0}}, {1010000,Msg{248,0,0}}, {1019979,Msg{144,55,98}}, {1019979,Msg{145,60,97}}, {1029979,Msg{128,55,0}}, {1029979,Msg{144,55,98}}, {1029979,Msg{129,60,0}}, {1029979,Msg{145,60,97}}}, std::vector<std::pair<Time,Msg>>{{1055000,Msg{250,0,0}}, {1055000,Msg{248,0,0}}, {1064979,Msg{153,36,101}}, {1064979,Msg{154,38,102}}, {1074979,Msg{137,36,0}}, {1074979,Msg{153,36,101}}, {1074979,Msg{138,38,0}}, {1074979,Msg{154,38,102}}}},
  {"earlier", std::vector<std::pair<Time,Msg>>{{1050000,Msg{250,0,0}}, {1050000,Msg{248,0,0}}, {1059979,Msg{144,55,98}}, {1059979,Msg{145,60,97}}, {1069979,Msg{128,55,0}}, {1069979,Msg{144,55,98}}, {1069979,Msg{129,60,0}}, {1069979,Msg{145,60,97}}}, std::vector<std::pair<Time,Msg>>{{1001000,Msg{250,0,0}}, {1001000,Msg{248,0,0}}, {1010979,Msg{153,36,101}}, {1010979,Msg{154,38,102}}, {1020979,Msg{137,36,0}}, {1020979,Msg{153,36,101}}, {1020979,Msg{138,38,0}}, {1020979,Msg{154,38,102}}}},
  {"swaps", std::vector<std::pair<Time,Msg>>{{1010000,Msg{250,0,0}}, {1010000,Msg{248,0,0}}, {1019979,Msg{153,55,98}}, {1019979,Msg{145,60,97}}, {1029979,Msg{137,55,0}}, {1029979,Msg{153,55,98}}, {1029979,Msg{129,60,0}}, {1029979,Msg{145,60,97}}}, std::vector<std::pair<Time,Msg>>{{1010000,Msg{250,0,0}}, {1010000,Msg{248,0,0}}, {1019979,Msg{144,36,101}}, {1019979,Msg{154,38,102}}, {1029979,Msg{128,36,0}}, {1029979,Msg{144,36,101}}, {1029979,Msg{138,38,0}}, {1029979,Msg{154,38,102}}}},
  {"stop", std::vector<std::pair<Time,Msg>>{{1010000,Msg{250,0,0}}, {1010000,Msg{248,0,0}}, {1019979,Msg{144,55,98}}, {1019979,Msg{145,60,97}}, {1029979,Msg{128,55,0}}, {1029979,Msg{144,55,98}}, {1029979,Msg{129,60,0}}, {1029979,Msg{145,60,97}}, {1080000,Msg{252,0,0}}, {1080000,Msg{128,55,0}}, {1080000,Msg{129,60,0}}}, std::vector<std::pair<Time,Msg>>{{1045000,Msg{250,0,0}}, {1045000,Msg{248,0,0}}, {1054979,Msg{153,36,101}}, {1054979,Msg{154,38,102}}, {1064979,Msg{137,36,0}}, {1064979,Msg{153,36,101}}, {1064979,Msg{138,38,0}}, {1064979,Msg{154,38,102}}, {1080000,Msg{252,0,0}}, {1080000,Msg{137,36,0}}, {1080000,Msg{138,38,0}}}},
};
    std::array<EquivalenceScenario,6> scenarios;
    scenarios[0] = {"one",midi::Routing{},false,midi::Split{},false};
    scenarios[1] = {"linked",midi::Routing{},true,midi::Split{12,3},false};
    {
        midi::Routing routing;
        routing.setOffset(0);
        scenarios[2] = {"later",routing,true,midi::Split{12,3,45},false};
    }
    {
        midi::Routing routing;
        routing.setOffset(40);
        scenarios[3] = {"earlier",routing,true,midi::Split{12,3,-20},false};
    }
    {
        midi::Routing routing;
        routing.assign(0,10);
        scenarios[4] = {"swaps",routing,true,midi::Split{12,3},false};
    }
    {
        midi::Routing routing;
        routing.setOffset(0);
        scenarios[5] = {"stop",routing,true,midi::Split{12,3,35},true};
    }
    REQUIRE(std::size(scenarios) == std::size(scenarioRecords));
    for (size_t i = 0; i < std::size(scenarios); ++i) {
        CAPTURE(i);
        CAPTURE(scenarios[i].name);
        const auto actual = runScenario(scenarios[i]);
        CHECK(actual[0] == scenarioRecords[i].first);
        CHECK(actual[1] == scenarioRecords[i].second);
    }
}

TEST_CASE("The generation check after a blocked send flushes before the pump returns") {
    midi::Output output;
    midi::Routing routing;
    output.route(midi::Output::all | midi::Output::clockBit,routing);
    const midi::PortMap map;
    midi::PortChannel channel(output.queue(0),map,0);
    output.block(output.epoch(),0,testRate,testFrames,15,true,{1,1});
    output.frame(0,120,false);
    output.synth(0,0,{55,98,100,true});
    std::vector<Msg> sent;
    bool cancelled = false;
    channel.pump(~Time{},[&](Msg message) {
        sent.push_back(message);
        if (!cancelled && message.status == 0x90) {
            cancelled = true;
            output.cancel();
        }
    });
    CHECK(sent == std::vector<Msg>{{0xfa},{0xf8},{0x90,55,98},{0xfc},{0x80,55}});
}

TEST_CASE("Healthy outputs close fast with the shared stop bound") {
    CHECK(midi::WorkerBank::stopBound == 500ms);
    Rig rig(3000ms);
    std::shared_ptr<FakeDeviceState> first, second;
    midi::DeviceInfo firstInfo, secondInfo;
    midi::Routing routing;
    openDual(rig,first,second,firstInfo,secondInfo,routing);
    emitAll(rig.output,steadyClockMicros()-40000,120);
    REQUIRE(waitFor([&] { return first->snapshot().size() == 3 && second->snapshot().size() == 3; }));
    const auto begin = SteadyClock::now();
    rig.ports.close();
    const auto elapsed = SteadyClock::now() - begin;
    CHECK(elapsed < 1500ms);
    CHECK(first->closeCount() == 1);
    CHECK(second->closeCount() == 1);
}


namespace {
std::atomic<midi::Output::Time> engineTestClock{0};
midi::Output::Time engineTestClockMicros() noexcept {
    return engineTestClock.load(std::memory_order_relaxed);
}
}

TEST_CASE("Stop between epoch snapshot and first block stays stale on both ports") {
    midi::Output out;
    midi::Routing routing;
    out.route(midi::Output::all | midi::Output::clockBit,routing,{0x300,3,0});
    const auto id = out.epoch();
    out.cancel();
    out.block(id,0,testRate,testFrames,15,true,{1,1});
    for (int frame = 0; frame < testFrames; ++frame) out.frame(frame,120,false);
    out.synth(0,0,{55,98,100,true});
    out.drum(2,drums::kick,101);
    for (unsigned port = 0; port < 2; ++port) {
        midi::Output::Event event;
        unsigned live = 0, stale = 0;
        while (out.pop(port,10000000,event)) {
            if (event.generation == out.epoch()) ++live;
            else ++stale;
        }
        CHECK_MESSAGE(live == 0,"port ",port+1," live events after Stop: ",live);
        CHECK_MESSAGE(stale == 3,"port ",port+1," stale events after Stop: ",stale);
    }
}

namespace {
void overflowRun(unsigned bad) {
    Rig rig;
    std::shared_ptr<FakeDeviceState> dev[2];
    midi::DeviceInfo firstInfo, secondInfo;
    midi::Routing routing;
    openDual(rig,dev[0],dev[1],firstInfo,secondInfo,routing);
    const unsigned good = 1-bad;
    const unsigned selection = midi::Output::all | midi::Output::clockBit;
    const midi::Split split{12,3};
    midi::Output reference;
    reference.route(selection,routing,midi::PortMap(routing,split).destination(routing.offsetMs()));
    struct Expected {
        Time deadline;
        Msg message;
    };
    std::vector<Expected> expected;
    auto mirror = [&](auto&& action) {
        action(rig.output);
        action(reference);
        for (unsigned port = 0; port < 2; ++port) {
            midi::Output::Event event;
            while (reference.pop(port,~Time{},event))
                if (port == good) expected.push_back({event.micros,event.data});
        }
    };
    const Time t = steadyClockMicros();
    mirror([&](midi::Output& output) { emitAll(output,t-40000,120); });
    REQUIRE(waitFor([&] {
        return dev[0]->snapshot().size() == 3 && dev[1]->snapshot().size() == 3;
    }));
    dev[bad]->setBlockOnNext();
    auto hitOutput = [&](midi::Output& output) {
        if (bad) output.drum(2,drums::snare,90);
        else output.synth(0,0,{60,90,100,true});
    };
    mirror(hitOutput);
    REQUIRE(dev[bad]->waitEntered());
    for (unsigned i = 0; i < midi::Output::capacity+16; ++i) mirror(hitOutput);
    REQUIRE(rig.output.overloaded(bad));
    CHECK_FALSE(rig.output.overloaded(good));
    CHECK(rig.ports.takeOverload() == int(bad+1));
    CHECK(rig.ports.takeOverload() == 0);
    CHECK(rig.ports.connected());
    CHECK(rig.ports.dual());
    for (int k = 0; k < 20; ++k) {
        mirror([&](midi::Output& output) {
            output.block(output.epoch(),t-30000+k*10000,testRate,testFrames,15,true,{1,1});
            for (int frame = 0; frame < testFrames; ++frame) output.frame(frame,120,false);
        });
        if (k == 5) mirror([&](midi::Output& output) { output.release(0,0); });
    }
    REQUIRE(waitFor([&] { return dev[good]->snapshot().size() >= expected.size(); },3000ms));
    std::this_thread::sleep_for(20ms);
    const auto actual = dev[good]->snapshot();
    const auto actualTimes = dev[good]->times();
    REQUIRE(actual.size() == expected.size());
    unsigned starts = 0, clocks = 0;
    bool noteOn = false, noteOff = false;
    for (size_t i = 0; i < actual.size(); ++i) {
        CHECK(actual[i] == expected[i].message);
        CHECK(actualTimes[i] + 2000 >= expected[i].deadline);
        const Time late = actualTimes[i] >= expected[i].deadline ? actualTimes[i]-expected[i].deadline : 0;
        CHECK(late <= 1000000);
        starts += actual[i].status == 0xfa;
        clocks += actual[i].status == 0xf8;
        if (good == 0 && actual[i] == Msg{0x90,55,98}) noteOn = true;
        if (good == 0 && actual[i] == Msg{0x80,55}) noteOff = true;
        if (good == 1 && actual[i] == Msg{0x99,36,101}) noteOn = true;
        if (good == 1 && actual[i] == Msg{0x89,36}) noteOff = true;
    }
    CHECK(starts == 1);
    CHECK(clocks >= 5);
    CHECK(noteOn);
    CHECK(noteOff);
    // Clock deadlines remain on the reference schedule (unbroken lookahead).
    std::vector<Time> expectedClocks;
    Time previous = 0;
    for (const auto& entry : expected) {
        if (entry.message.status != 0xf8) continue;
        if (previous) CHECK(entry.deadline - previous >= 20600);
        if (previous) CHECK(entry.deadline - previous <= 21000);
        previous = entry.deadline;
        expectedClocks.push_back(entry.deadline);
    }
    CHECK(expectedClocks.size() == clocks);
    dev[bad]->release();
    rig.ports.close();
}
} // namespace

TEST_CASE("Output 2 overflow keeps rendering with one Start, all clocks and a released note") {
    overflowRun(1);
}

TEST_CASE("Output 1 overflow keeps rendering with one Start, all clocks and a released note") {
    overflowRun(0);
}

TEST_CASE("A newly failed output is reported once and again after a route change") {
    Rig rig;
    std::shared_ptr<FakeDeviceState> first, second;
    midi::DeviceInfo firstInfo, secondInfo;
    midi::Routing routing;
    openDual(rig,first,second,firstInfo,secondInfo,routing);
    const unsigned selection = midi::Output::all | midi::Output::clockBit;
    emitAll(rig.output,steadyClockMicros()-40000,120);
    REQUIRE(waitFor([&] { return first->snapshot().size() == 3 && second->snapshot().size() == 3; }));
    second->setBlockOnNext();
    rig.output.drum(2,drums::snare,90);
    REQUIRE(second->waitEntered());
    for (unsigned i = 0; i < midi::Output::capacity+16; ++i) rig.output.drum(2,drums::kick,110);
    REQUIRE(rig.output.overloaded(1));
    CHECK(rig.ports.overloaded() == 2);
    CHECK(rig.ports.takeOverload() == 2);
    CHECK(rig.ports.takeOverload() == 0);
    CHECK(rig.ports.connected());
    CHECK(rig.ports.dual());
    CHECK(first->closeCount() == 0);
    midi::Routing shifted = routing;
    shifted.setOffset(10);
    REQUIRE(rig.ports.route(selection,shifted));
    CHECK_FALSE(rig.output.overloaded(1));
    CHECK(rig.ports.takeOverload() == 0);
    rig.output.drum(2,drums::snare,90);
    CHECK(rig.output.overloaded(1));
    CHECK(rig.ports.takeOverload() == 2);
    CHECK(rig.ports.takeOverload() == 0);
    second->release();
    rig.ports.close();
}

TEST_CASE("Clearing an overflow fault cannot revive old events") {
    midi::Output output;
    midi::Routing routing;
    output.route(midi::Output::all | midi::Output::clockBit,routing);
    const auto oldEpoch = output.epoch();
    output.block(oldEpoch,0,testRate,testFrames,15,true,{1,1});
    output.frame(0,120,false);
    for (unsigned i = 0; i < midi::Output::capacity+2; ++i) output.drum(2,drums::kick,110);
    REQUIRE(output.overloaded(0));
    output.route(midi::Output::all | midi::Output::clockBit,routing);
    CHECK_FALSE(output.overloaded(0));
    CHECK(output.epoch() != oldEpoch);
    midi::Output::Event event;
    unsigned live = 0;
    while (output.pop(0,~Time{},event))
        live += event.generation == output.epoch();
    CHECK(live == 0);
    output.block(output.epoch(),20000,testRate,testFrames,15,true,{1,1});
    output.frame(0,120,false);
    REQUIRE(output.pop(0,100000000,event));
    CHECK(event.generation == output.epoch());
}

TEST_CASE("Renewing a queue keeps the shared transport generation") {
    midi::Output output;
    midi::Routing routing;
    output.route(midi::Output::all | midi::Output::clockBit,routing);
    const auto firstQueue = output.queue(0);
    const auto epoch = output.epoch();
    output.renewQueue(0);
    const auto renewed = output.queue(0);
    CHECK(renewed != firstQueue);
    CHECK(renewed->generation.get() == firstQueue->generation.get());
    CHECK(renewed->generation->load() == epoch);
    std::atomic<bool> stop{false};
    std::thread canceller([&] {
        while (!stop.load(std::memory_order_relaxed)) output.cancel();
    });
    for (int i = 0; i < 200; ++i) output.renewQueue(0);
    stop.store(true,std::memory_order_relaxed);
    canceller.join();
    const auto lastQueue = output.queue(0);
    CHECK(lastQueue->generation->load() == output.epoch());
    CHECK(lastQueue->generation.get() == firstQueue->generation.get());
}

TEST_CASE("Engine render keeps the healthy output after a blocked port overflows") {
    auto engine = std::make_unique<Engine>();
    engine->prepare(testRate);
    for (auto& synth : engine->bass) {
        synth.mode.store(Poly::poly);
        for (int row = 0; row < Poly::count; ++row)
            for (int step = 0; step < Clock::steps; ++step)
                synth.lane(row).set(step,{48,100,100,true,false,false,100,4});
    }
    for (auto& kit : engine->kits)
        for (auto& lane : kit.lanes) lane.pattern.loadStarter({});
    engine->kits[0].lanes[drums::kick].pattern.set(0,{36,100,100,true});
    engine->setTempo(300);
    FakeFactory factory;
    factory.add("engine-1","Engine output 1").add("engine-2","Engine output 2");
    auto first = factory.state("engine-1");
    auto second = factory.state("engine-2");
    const auto firstInfo = deviceInfo("engine-1","Engine output 1");
    const auto secondInfo = deviceInfo("engine-2","Engine output 2");
    const unsigned selection = midi::Output::all | midi::Output::clockBit;
    midi::Routing routing;
    midi::Ports ports(engine->midiOut,factory,engineTestClockMicros,stopLimit);
    REQUIRE(ports.open(firstInfo,selection,routing));
    REQUIRE(ports.setSplit(&secondInfo,{12,3},selection,routing));
    {
        std::lock_guard lock(first->mutex);
        first->blockAt = 0;
        first->entered = false;
        first->released = false;
    }
    Time micros = 1000000;
    engineTestClock.store(micros,std::memory_order_relaxed);
    engine->play();
    engine->render(nullptr,0,512,-1,micros);
    micros += 50000;
    engineTestClock.store(micros,std::memory_order_relaxed);
    REQUIRE(first->waitEntered());
    int blocks = 1;
    for (; blocks < 400 && !engine->midiOut.overloaded(0); ++blocks) {
        micros += 512*1000000/testRate;
        engineTestClock.store(micros,std::memory_order_relaxed);
        engine->render(nullptr,0,512,-1,micros);
    }
    REQUIRE(blocks < 400);
    REQUIRE(engine->midiOut.overloaded(0));
    CHECK_FALSE(engine->midiOut.overloaded(1));
    CHECK(ports.takeOverload() == 1);
    CHECK(ports.takeOverload() == 0);
    REQUIRE(waitFor([&] { return second->snapshot().size() > 10; }));
    const auto before = second->snapshot();
    unsigned startsBefore = 0;
    std::ptrdiff_t clocksBefore = 0;
    for (const auto& message : before) {
        startsBefore += message.status == 0xfa;
        clocksBefore += message.status == 0xf8;
    }
    CHECK(startsBefore == 1);
    for (int k = 0; k < 40; ++k) {
        micros += 512*1000000/testRate;
        engineTestClock.store(micros,std::memory_order_relaxed);
        engine->render(nullptr,0,512,-1,micros);
    }
    REQUIRE(waitFor([&] {
        const auto sent = second->snapshot();
        return std::count(sent.begin(),sent.end(),Msg{0xf8}) > clocksBefore
            && std::find(sent.begin(),sent.end(),Msg{0x89,36}) != sent.end();
    }));
    const auto after = second->snapshot();
    unsigned starts = 0;
    std::ptrdiff_t clocks = 0;
    bool noteOn = false, noteOff = false;
    for (const auto& message : after) {
        starts += message.status == 0xfa;
        clocks += message.status == 0xf8;
        noteOn = noteOn || message == Msg{0x99,36,100};
        noteOff = noteOff || message == Msg{0x89,36};
    }
    CHECK(starts == 1);
    CHECK(clocks > clocksBefore);
    CHECK(clocks > 10);
    CHECK(noteOn);
    CHECK(noteOff);
    first->release();
    ports.close();
    CHECK(second->closeCount() == 1);
    CHECK(first->closeCount() == 1);
}

TEST_CASE("Single output overflow is reported once and stays connected until close") {
    Rig rig;
    rig.factory.add("only","Only Device");
    auto only = rig.factory.state("only");
    const auto onlyInfo = deviceInfo("only","Only Device");
    const unsigned selection = midi::Output::all | midi::Output::clockBit;
    midi::Routing routing;
    REQUIRE(rig.ports.open(onlyInfo,selection,routing));
    {
        std::lock_guard lock(only->mutex);
        only->blockAt = 0;
        only->entered = false;
        only->released = false;
    }
    emitAll(rig.output,steadyClockMicros()-40000,120);
    REQUIRE(only->waitEntered());
    for (unsigned i = 0; i < midi::Output::capacity+16; ++i) rig.output.drum(2,drums::kick,110);
    REQUIRE(rig.output.overloaded(0));
    CHECK_FALSE(rig.ports.dual());
    CHECK(rig.ports.connected());
    CHECK(rig.ports.overloaded() == 1);
    CHECK(rig.ports.takeOverload() == 1);
    CHECK(rig.ports.takeOverload() == 0);
    only->release();
    rig.ports.close();
    CHECK(only->closeCount() == 1);
}

TEST_CASE("An overflow first noticed while a route is being applied does not mute the next run") {
    midi::Output output;
    midi::Routing routing;
    const unsigned selection = midi::Output::all | midi::Output::clockBit;
    output.route(selection,routing);
    const auto queue = output.queue(0);
    midi::PortChannel channel(queue,{},0);
    std::vector<Msg> sent;
    auto send = [&](Msg message) { sent.push_back(message); };
    output.block(output.epoch(),0,testRate,testFrames,15,true,{1,1});
    output.frame(0,120,false);
    channel.pump(1000000,send);
    REQUIRE(sent == std::vector<Msg>{{0xfa},{0xf8}});
    for (unsigned i = 0; i < midi::Output::capacity+2; ++i) output.drum(2,drums::kick,110);
    REQUIRE(output.overloaded(0));
    // route() cancels first and then clears the fault. The worker runs between.
    output.cancel();
    channel.pump(1000000,send);
    CHECK(sent.back() == Msg{0xfc});
    queue->fault.store(false);
    sent.clear();
    output.block(output.epoch(),20000,testRate,testFrames,15,true,{1,1});
    output.frame(0,120,false);
    channel.pump(1000000,send);
    CHECK(sent == std::vector<Msg>{{0xfa},{0xf8}});
}
