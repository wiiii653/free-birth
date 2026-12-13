#include "midi/Loopback.h"
#include <doctest/doctest.h>
#include <cmath>

using fb::midi::ClockReturn;
namespace {
void fill(ClockReturn& port, int bpm, int delay, int jump = 0) {
    port.receive(0xfa,1000000+delay);
    for (int i=0; i<96; ++i) {
        auto at = 1000000+delay+std::llround(2500000.0*i/bpm);
        port.receive(0xf8,at+(i>=48 ? jump : 0));
    }
}
}
TEST_CASE("Loopback pairs by ordinal after Start across tempo and delay extremes") {
    for (int bpm : {40,113,120,300})
        for (int delay : {-139000,-100,0,500,65000,139000}) {
            ClockReturn a,b;
            a.receive(0xfc,20);
            a.receive(0xf8,30);
            a.receive(0x90,40);
            CHECK(a.progress()==0);
            fill(a,bpm,0);
            CHECK_FALSE(ClockReturn::compare(a,b,bpm));
            fill(b,bpm,delay);
            b.receive(0xf8,9900000);
            a.receive(0xfc,9900000);
            const auto result=ClockReturn::compare(a,b,bpm);
            REQUIRE(result);
            CHECK(result->medianMs==delay/1000.);
            CHECK(result->jitterMs==0);
            CHECK(result->gapsMs.back()==delay/1000.);
        }
}
TEST_CASE("Loopback measures signed median and nearest rank p95 absolute deviation") {
    ClockReturn a,b;
    fill(a,100,0);
    b.receive(0xfa,1000000);
    for (int i=0; i<96; ++i)
        b.receive(0xf8,1000000+i*25000+(i<48 ? 500 : 1500)+(i>=91 ? (i-90)*1000 : 0));
    auto result=ClockReturn::compare(a,b,100);
    REQUIRE(result);
    CHECK(result->medianMs==1);
    CHECK(result->jitterMs==1.5);
    CHECK(result->gapsMs.front()==0.5);
    CHECK(result->gapsMs.back()==6.5);
}
TEST_CASE("Loopback rejects interruptions, lost ticks, duplicates, late first ticks and wrong tempo") {
    ClockReturn a;
    fill(a,125,0);
    for (auto status : {0xfa,0xfb,0xfc}) {
        ClockReturn b;
        b.receive(0xfa,100);
        b.receive(0xf8,105);
        b.receive(status,200);
        fill(b,125,0);
        CHECK(b.progress()==ClockReturn::interrupted);
        CHECK_FALSE(ClockReturn::compare(a,b,125));
    }
    for (int jump : {-25000,-20000,-10000,10000,20000}) {
        ClockReturn b;
        fill(b,125,30000,jump);
        CHECK_FALSE(ClockReturn::compare(a,b,125));
    }
    ClockReturn c;
    c.receive(0xfa,1000);
    for (int i=0; i<96; ++i) c.receive(0xf8,21000+i*20000);
    CHECK_FALSE(ClockReturn::compare(a,c,125));
    CHECK_FALSE(ClockReturn::compare(a,a,0));
    CHECK_FALSE(ClockReturn::compare(a,a,250));
}
