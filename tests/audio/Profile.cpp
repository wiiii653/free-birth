#include "audio/Engine.h"
#include <memory>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <new>
#ifdef _WIN32
#include <malloc.h>
#endif
#ifdef FB_WRAP
#include <pthread.h>
#endif

namespace {
thread_local bool measuring = false;
thread_local unsigned heapCalls = 0, lockCalls = 0;
void countHeap() noexcept { if (measuring) ++heapCalls; }

void* allocate(std::size_t n, std::size_t alignment = 0) {
    countHeap();
    if (n == 0) n = 1;
    void* ptr = nullptr;
    if (alignment == 0) ptr = std::malloc(n);
#ifdef _WIN32
    else ptr = _aligned_malloc(n, alignment);
#else
    else if (posix_memalign(&ptr, alignment, n) != 0) ptr = nullptr;
#endif
    if (!ptr) throw std::bad_alloc();
    return ptr;
}
void release(void* ptr, bool aligned = false) noexcept {
    countHeap();
#ifdef _WIN32
    if (aligned) return _aligned_free(ptr);
#else
    (void) aligned;
#endif
    std::free(ptr);
}
}

void* operator new(std::size_t n) { return allocate(n); }
void* operator new[](std::size_t n) { return allocate(n); }
void* operator new(std::size_t n, std::align_val_t a) { return allocate(n, std::size_t(a)); }
void* operator new[](std::size_t n, std::align_val_t a) { return allocate(n, std::size_t(a)); }
void operator delete(void* p) noexcept { release(p); }
void operator delete[](void* p) noexcept { release(p); }
void operator delete(void* p, std::size_t) noexcept { release(p); }
void operator delete[](void* p, std::size_t) noexcept { release(p); }
void operator delete(void* p, std::align_val_t) noexcept { release(p, true); }
void operator delete[](void* p, std::align_val_t) noexcept { release(p, true); }
void operator delete(void* p, std::size_t, std::align_val_t) noexcept { release(p, true); }
void operator delete[](void* p, std::size_t, std::align_val_t) noexcept { release(p, true); }

#ifdef FB_WRAP
extern "C" {
void* __real_malloc(size_t);
void* __real_calloc(size_t, size_t);
void* __real_realloc(void*, size_t);
void __real_free(void*);
int __real_pthread_mutex_lock(pthread_mutex_t*);
int __real_pthread_mutex_trylock(pthread_mutex_t*);
void* __wrap_malloc(size_t n) { countHeap(); return __real_malloc(n); }
void* __wrap_calloc(size_t n, size_t size) { countHeap(); return __real_calloc(n, size); }
void* __wrap_realloc(void* p, size_t n) { countHeap(); return __real_realloc(p, n); }
void __wrap_free(void* p) { countHeap(); __real_free(p); }
int __wrap_pthread_mutex_lock(pthread_mutex_t* m) {
    if (measuring) ++lockCalls;
    return __real_pthread_mutex_lock(m);
}
int __wrap_pthread_mutex_trylock(pthread_mutex_t* m) {
    if (measuring) ++lockCalls;
    return __real_pthread_mutex_trylock(m);
}
}
#endif

namespace {
using Timer = std::chrono::steady_clock;
constexpr int blocks = 512;

bool profile(std::ostream& out, int rate, int frames, bool sendsActive) {
    auto eStorage = std::make_unique<fb::Engine>();
    fb::Engine& e = *eStorage;
    e.prepare(rate);
    e.setTempo(193);
    e.swing.store(64);
    for (auto& synth : e.bass) {
        synth.mode.store(fb::Poly::poly);
        for (int row = 0; row < fb::Poly::count; ++row)
            for (int i = 0; i < 16; ++i)
                synth.lane(row).set(i, {36 + i + 4*row, 110, 75, true, true, false, 100, 4, 74, 88});
    }
    for (auto& kit : e.kits)
        for (int row = 0; row < kit.size(); ++row)
            for (int i = 0; i < 16; ++i)
                kit.lanes[row].pattern.set(i, {36, 100, 60, true, true, false, 100, 4});
    for (int i = 0; i < fb::fx::count; ++i) e.effects.values[i].store(fb::fx::ranges[i].high);
    for (int i = 0; i < 4; ++i) {
        e.tracks[i].resolution.store(i);
        if (sendsActive) {
            e.tracks[i].delaySend.store(100);
            e.tracks[i].reverbSend.store(100);
            e.tracks[i].crunch.set(fb::fx::Crunch::levelSteps, i % 3);
            e.tracks[i].crunch.set(fb::fx::Crunch::rate, 1 + (i % 5));
            e.tracks[i].crunch.set(fb::fx::Crunch::push, 6 + i * 5);
            e.tracks[i].crunch.set(fb::fx::Crunch::low, -6 + i * 4);
            e.tracks[i].crunch.set(fb::fx::Crunch::high, 8 - i * 4);
            e.tracks[i].crunch.set(fb::fx::Crunch::filter, 1);
            e.tracks[i].crunch.set(fb::fx::Crunch::mix, 75 + i * 8);
        }
    }
    e.effects.sound.apply({24, 81, 70, 31, 95, 80, -24, 8, 3, 240, 6, 90, 2});
    for (auto& synth : e.bass) {
        synth.synth.set(fb::acid::layer, 90);
        synth.synth.set(fb::acid::sub, 55);
        synth.synth.set(fb::acid::lfoDepth, 92);
    }
    for (int i = 0; i < 2; ++i) {
        auto& chipControls = e.bass[i].chip;
        chipControls.set(fb::chip::on, 1);
        chipControls.set(fb::chip::wave, i ? 4 : 1);
        chipControls.set(fb::chip::clock, i);
        chipControls.set(fb::chip::volume, 1);
        chipControls.set(fb::chip::fade, 55 + i * 25);
        chipControls.set(fb::chip::arp, i ? 5 : 1);
        chipControls.set(fb::chip::speed, 1 + i);
        chipControls.set(fb::chip::filter, 1);
    }
    auto samples = fb::drums::factory(0);
    samples[0].normalize = true;
    e.kits[0].assign(samples);
    fb::midi::Routing routing;
    routing.assign(0,16);
    routing.assign(2,2);
    routing.setOffset(25);
    e.midiOut.route(fb::midi::Output::all | fb::midi::Output::clockBit,routing);
    if (!e.record()) return false;
    e.gestures.store(15);
    std::array<double, blocks> times{};
    float left[512], right[512];
    float* planes[]{left, right};
    heapCalls = lockCalls = 0;
    float peak = 0;
    const double budget = frames * 1.0e6 / rate;
    int late = 0;
    for (int i = 0; i < blocks; ++i) {
        if (i % 64 == 0) {
            samples[0].start = i;
            e.kits[0].assign(samples);
            e.listen.play(samples[1]);
        }
        if (i == 256) {
            e.stop();
            e.player.select(1);
            if (!e.recordNotes(false)) return false;
        }
        if (i >= 256) {
            e.player.post(51, i % 2 ? 0 : 108, 0, 2);
            e.player.post(62, i % 2 ? 0 : 84, 0);
        }
        const auto micros = std::uint64_t(i)*frames*1000000/rate;
        const auto start = Timer::now();
        measuring = true;
        e.render(planes, 2, frames, -1, micros);
        measuring = false;
        times[i] = std::chrono::duration<double, std::micro>(Timer::now() - start).count();
        late += times[i] > budget;
        if (e.midiOut.overloaded()) return false;
        fb::midi::Output::Event event;
        while (e.midiOut.pop(micros,event)) {}
        for (auto channel : planes)
            for (int j = 0; j < frames; ++j) {
                if (!std::isfinite(channel[j]) || std::abs(channel[j]) > 1) return false;
                peak = std::max(peak, std::abs(channel[j]));
            }
    }
    std::sort(times.begin(), times.end());
    out << NATTERJACK_VERSION << ',' << rate << ',' << frames << ',' << blocks << ',' << budget
        << ',' << times[blocks / 2 - 1] << ',' << times[(99 * blocks + 99) / 100 - 1] << ','
        << times.back() << ',' << late << ',' << heapCalls << ',';
#ifdef FB_WRAP
    out << lockCalls;
#else
    out << "unmeasured";
#endif
    out << ',' << peak << ',' << (sendsActive ? 1 : 0) << '\n';
    return peak > 0 && !heapCalls && !lockCalls;
}
}

int main(int argc, char** argv) {
    // Check that the instrumentation itself is active before trusting zeroes.
    measuring = true;
    void* (*volatile make)(std::size_t) = &::operator new;
    auto* test = make(8);
    ::operator delete(test);
    if (heapCalls < 2) return 2;
#ifdef FB_WRAP
    // Exercise the real call sites through volatile pointers so optimisers
    // cannot elide a matched allocation/free or replace it with a builtin.
    auto* volatile callMalloc = &std::malloc;
    auto* volatile callCalloc = &std::calloc;
    auto* volatile callRealloc = &std::realloc;
    auto* volatile callFree = &std::free;
    heapCalls = 0;
    void* first = callMalloc(16);
    void* second = callCalloc(2, 8);
    if (!first || !second || heapCalls != 2) return 2;
    first = callRealloc(first, 32);
    if (!first || heapCalls != 3) return 2;
    callFree(first);
    callFree(second);
    if (heapCalls != 5) return 2;
    pthread_mutex_t probe = PTHREAD_MUTEX_INITIALIZER;
    pthread_mutex_lock(&probe);
    pthread_mutex_unlock(&probe);
    if (pthread_mutex_trylock(&probe) != 0) return 2;
    pthread_mutex_unlock(&probe);
    pthread_mutex_destroy(&probe);
    if (lockCalls != 2) return 2;
#endif
    measuring = false;
    std::ofstream file;
    if (argc == 2) file.open(argv[1]);
    std::ostream& out = argc == 2 ? static_cast<std::ostream&>(file) : std::cout;
    out << "version,rate_hz,frames,blocks,budget_us,median_us,p99_us,max_us,late_blocks,heap_calls,mutex_calls,peak,sends\n";
    for (bool sendsActive : {false, true})
        for (int rate : {44100, 48000, 96000})
            for (int frames : {128, 256, 512})
                if (!profile(out, rate, frames, sendsActive)) return 1;
    out.flush();
    return out ? 0 : 1;
}
