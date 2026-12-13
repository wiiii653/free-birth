#include "transport/Clock.h"
#include <doctest/doctest.h>
#include <initializer_list>

using fb::Clock;

TEST_CASE("edges land on the ceiling of absolute rational sixteenths") {
    for (int rate : {44100, 48000, 96000}) {
        for (int bpm : {40, 120, 137, 299, 300}) {
            Clock clock;
            clock.prepare(rate);
            clock.setTempo(bpm);
            clock.play();
            const auto duration = 15LL * rate;
            int events = 0;
            for (int i = 0; i < rate * 10; ++i) {
                if (clock.tick()) {
                    INFO("rate=" << rate << " bpm=" << bpm << " event=" << events);
                    CHECK(i == (events * duration + bpm - 1) / bpm);
                    CHECK(clock.step() == events % 16);
                    ++events;
                }
            }
            CHECK(events == 1 + (rate * 10LL - 1) * bpm / duration);
        }
    }
}

TEST_CASE("tempo changes preserve phase and Stop resets the timeline") {
    Clock clock;
    clock.prepare(48000);
    CHECK_FALSE(clock.tick());
    clock.play();
    CHECK(clock.tick());
    for (int i = 1; i < 3000; ++i)
        REQUIRE_FALSE(clock.tick());
    clock.setTempo(240);
    clock.play();
    for (int i = 0; i < 1500; ++i)
        REQUIRE_FALSE(clock.tick());
    CHECK(clock.frame() == 4500);
    CHECK(clock.tick());
    CHECK(clock.step() == 1);
    clock.stop();
    CHECK_FALSE(clock.tick());
    CHECK(clock.frame() == 0);
    CHECK(clock.step() == 0);
    clock.play();
    CHECK(clock.tick());
    CHECK(clock.frame() == 1);
}

TEST_CASE("fractional boundaries do not drift over ten thousand steps") {
    Clock clock;
    clock.prepare(44100);
    clock.setTempo(271);
    clock.play();
    int count = 0;
    for (int i = 0; i < 25000000; ++i) {
        if (clock.tick()) {
            REQUIRE(i == (count * 44100LL * 15 + 270) / 271);
            ++count;
        }
    }
    CHECK(count > 10000);
}
