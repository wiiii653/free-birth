#include "audio/Engine.h"
#include "midi/Output.h"
#include "midi/Ports.h"
#include "midi/Split.h"
#include "sequencer/BankEdit.h"
#include "sequencer/PatternEditor.h"
#include "PatternProbe.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <condition_variable>
#include <cstdio>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace {
fb::midi::Output::Time steadyClockMicros() noexcept {
    using namespace std::chrono;
    return fb::midi::Output::Time(duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count());
}
using namespace fb;
using namespace std::chrono_literals;
using Timer = std::chrono::steady_clock;

unsigned next(unsigned& state) noexcept {
    state = state * 1664525u + 1013904223u;
    return state >> 8;
}

int range(unsigned& state, int low, int high) {
    return low + int(next(state) % unsigned(high - low + 1));
}

Step randomStep(unsigned& state, bool drum, int index) {
    Step step;
    step.note = drum ? 36 : range(state, Pattern::minNote, Pattern::maxNote);
    step.velocity = range(state, 1, 127);
    step.gate = range(state, 1, 100);
    step.enabled = next(state) % 5 != 0;
    step.accent = (next(state) & 1u) != 0;
    step.slide = (next(state) & 1u) != 0;
    step.probability = next(state) % 3 == 0 ? range(state, 0, 100) : 100;
    step.ratchets = range(state, 1, 4);
    step.lockA = next(state) % 3 == 0 ? range(state, -1, 100) : -1;
    step.lockB = next(state) % 3 == 0 ? range(state, -1, 100) : -1;
    step.lockC = next(state) % 3 == 0 ? range(state, -1, 100) : -1;
    step.lockD = drum || next(state) % 3 != 0 ? -1 : range(state, -1, 100);
    step.lockE = drum || next(state) % 3 != 0 ? -1 : range(state, -1, 100);
    step.shift = next(state) % 4 == 0 ? range(state, -12, 12) : 0;
    step.protect = next(state) % 10 == 0 && index % 2 == 0;
    return step;
}
}

namespace {
std::atomic<std::uint64_t> simulatedMicros{0};
midi::Output::Time simulationClock() noexcept {
    return simulatedMicros.load(std::memory_order_relaxed);
}

struct ThreadDeviceState {
    std::atomic<int> sent{0}, notes{0}, clocks{0}, closes{0}, bad{0};
    std::atomic<bool> slow{false};
    std::mutex mutex;
    std::condition_variable cv;
    bool blockNext{false}, entered{false}, released{false};

    void setBlockOnNext() {
        std::lock_guard lock(mutex);
        blockNext = true;
        entered = false;
        released = false;
    }
    bool waitEntered() {
        std::unique_lock lock(mutex);
        return cv.wait_for(lock,std::chrono::seconds(2),[&] { return entered; });
    }
    void release() {
        {
            std::lock_guard lock(mutex);
            released = true;
        }
        cv.notify_all();
    }
};

struct ThreadDevice final : midi::OutputDevice {
    explicit ThreadDevice(std::shared_ptr<ThreadDeviceState> deviceState) : shared(std::move(deviceState)) {}
    ~ThreadDevice() override { shared->closes.fetch_add(1); }
    void send(const midi::Output::Message& message) override {
        bool shouldBlock = false;
        {
            std::unique_lock lock(shared->mutex);
            if (shared->blockNext && !shared->entered) {
                shouldBlock = true;
                shared->entered = true;
                shared->cv.notify_all();
                shared->cv.wait(lock,[&] { return shared->released; });
            }
        }
        if (shouldBlock) shared->blockNext = false;
        const int index = shared->sent.fetch_add(1);
        if (shared->slow.load() && index % 400 == 0)
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        static_cast<void>(index);
        if (message.status >= 0xf0) {
            if (message.status != 0xfa && message.status != 0xf8 && message.status != 0xfc)
                shared->bad.store(1);
            if (message.status == 0xf8) shared->clocks.fetch_add(1);
            return;
        }
        const int kind = message.status & 0xf0;
        if ((kind != 0x80 && kind != 0x90) || message.status > 0x9f || message.velocity > 127)
            shared->bad.store(1);
        shared->notes.fetch_add(1);
    }
    std::shared_ptr<ThreadDeviceState> shared;
};

struct ThreadFactory final : midi::DeviceFactory {
    struct Entry {
        midi::DeviceInfo info;
        std::shared_ptr<ThreadDeviceState> state;
        bool online{true};
    };
    std::vector<Entry> devices;
    ThreadFactory& add(const char* id, const char* name, bool slow = false) {
        auto state = std::make_shared<ThreadDeviceState>();
        state->slow.store(slow);
        devices.push_back({{id,name},state,true});
        return *this;
    }
    std::shared_ptr<ThreadDeviceState> state(const char* id) {
        for (const auto& entry : devices)
            if (entry.info.id == id) return entry.state;
        return {};
    }
    std::vector<midi::DeviceInfo> available() override {
        std::vector<midi::DeviceInfo> result;
        for (const auto& entry : devices)
            if (entry.online) result.push_back(entry.info);
        return result;
    }
    std::unique_ptr<midi::OutputDevice> open(const midi::DeviceInfo& wanted) override {
        for (const auto& entry : devices)
            if (entry.online && entry.info == wanted)
                return std::make_unique<ThreadDevice>(entry.state);
        return {};
    }
};
}

namespace {
int wholePatternStress() {
    using namespace fb::probe;
    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    engine.bass[0].mode.store(Poly::poly);
    engine.selectSlot(0, 0);
    engine.selectSlot(2, 0);
    engine.prepare(48000);
    engine.setGain(-30);
    engine.play();
    std::vector<SlotState> synth{canonicalState(0, 0), canonicalState(0, 1), canonicalState(0, 2)};
    std::vector<SlotState> kit{canonicalState(2, 0), canonicalState(2, 1), canonicalState(2, 2)};
    std::array<Bank, 3> synthBanks{};
    std::array<Bank, 3> kitBanks{};
    for (int v = 0; v < 3; ++v) {
        synthBanks[v] = canonicalBank(0, v);
        kitBanks[v] = canonicalBank(2, v);
    }
    write(engine, 0, 0, synth[0]);
    write(engine, 2, 0, kit[0]);
    PatternEditor synthEditor(engine.bass[0]);
    std::vector<std::unique_ptr<PatternEditor>> kitEditors;
    for (int row = 0; row < engine.kits[0].size(); ++row)
        kitEditors.push_back(std::make_unique<PatternEditor>(engine.kits[0].lanes[row].pattern));
    const auto synthAt = [&](int) -> PatternEditor& { return synthEditor; };
    const auto kitAt = [&](int row) -> PatternEditor& { return *kitEditors[row]; };
    std::atomic<bool> stop{false}, failed{false}, started{false};
    std::atomic<unsigned> blocks{0}, operations{0};
    std::thread audio([&] {
        constexpr int sizes[]{64, 97, 128, 257, 37, 511, 83, 301};
        std::array<float, 1024> left{}, right{};
        float* outputs[]{left.data(), right.data()};
        PlaybackCapture capture;
        engine.observePlayback(&captureRead, &capture);
        unsigned block = 0;
        std::uint64_t frames = 0;
        started.store(true, std::memory_order_release);
        while (!stop.load(std::memory_order_relaxed)) {
            const int count = sizes[block % std::size(sizes)];
            capture.clear();
            engine.render(outputs, 2, count, -1, frames * 1000000u / 48000u);
            frames += std::uint64_t(count);
            for (int side = 0; side < 2; ++side)
                for (int i = 0; i < count; ++i)
                    if (!std::isfinite(outputs[side][i]))
                        failed.store(true, std::memory_order_relaxed);
            int whichSynth = -1, whichKit = -1;
            if (capture.overflow
                || !matchesAny(engine, 0, 0, synth, &whichSynth)
                || !matchesAny(engine, 2, 0, kit, &whichKit)) {
                failed.store(true, std::memory_order_relaxed);
                break;
            }
            for (int i = 0; i < capture.count; ++i) {
                const auto& read = capture.reads[i];
                if (read.track == 0 && read.slot == 0
                    && !matchesRead(read, 0, 0, synth[whichSynth]))
                    failed.store(true, std::memory_order_relaxed);
                if (read.track == 2 && read.slot == 0
                    && !matchesRead(read, 2, 0, kit[whichKit]))
                    failed.store(true, std::memory_order_relaxed);
            }
            ++block;
        }
        engine.observePlayback(nullptr, nullptr);
        blocks.store(block, std::memory_order_relaxed);
    });
    while (!started.load(std::memory_order_acquire))
        std::this_thread::yield();
    const auto deadline = Timer::now() + std::chrono::milliseconds(600);
    unsigned version = 0, count = 0;
    while (!failed.load(std::memory_order_relaxed) && Timer::now() < deadline) {
        pasteBank(engine, 0, synthBanks[version], false, synthAt);
        pasteBank(engine, 2, kitBanks[(version + 1) % 3], false, kitAt);
        version = (version + 1) % 3;
        ++count;
    }
    stop.store(true, std::memory_order_relaxed);
    audio.join();
    operations.store(count, std::memory_order_relaxed);
    std::printf("engine_threads: whole-pattern stress %llu blocks, %llu operations\n",
                static_cast<unsigned long long>(blocks.load()),
                static_cast<unsigned long long>(operations.load()));
    return failed.load() || blocks.load() == 0 || operations.load() == 0 ? 1 : 0;
}
}

int main() {
    constexpr int rate = 48000;
    constexpr auto duration = std::chrono::milliseconds(2500);
    auto engineStorage = std::make_unique<Engine>();
    Engine& engine = *engineStorage;
    engine.prepare(rate);
    for (auto& synth : engine.bass) {
        synth.mode.store(Poly::poly);
        synth.synth.set(acid::cutoff, 1400);
        synth.synth.set(acid::sub, 35);
        synth.synth.set(acid::lfoDepth, 45);
        for (int row = 0; row < Poly::count; ++row)
            for (int i = 0; i < Clock::steps; ++i)
                synth.lane(row).set(i, {36 + (i + row * 3) % 24, 90 + int((i * 7) % 35),
                                        60 + int((i * 11) % 35), i % 2 == 0 || row == 0,
                                        i % 4 == 0, i % 7 == 0, 100, 1 + int((i + row) % 3),
                                        -1, -1, 0, false, 50, 50, 50});
    }
    for (auto& kit : engine.kits)
        for (int row = 0; row < kit.size(); ++row)
            for (int i = 0; i < Clock::steps; ++i)
                kit.lanes[row].pattern.set(i, {36, 80 + int((i * 5) % 40), 60,
                                              (i + row) % 3 == 0, row == 0 && i % 4 == 0, false,
                                              100, 1, -1, -1, 0, false, 50});
    for (int i = 0; i < fx::count; ++i)
        engine.effects.values[i].store(fx::ranges[i].high / (i % 3 == 0 ? 4 : 2));
    engine.effects.sound.apply({18, 72, 65, 12, 45, 35, -20, 4, 8, 180, 4, 55, 1});
    midi::Routing initial;
    initial.assign(0, 16);
    initial.assign(2, 2);
    initial.setOffset(25);
    ThreadFactory factory;
    factory.add("thread-1","Thread output 1");
    factory.add("thread-2","Thread output 2",true);
    auto firstState = factory.state("thread-1");
    auto secondState = factory.state("thread-2");
    const midi::DeviceInfo firstInfo{"thread-1","Thread output 1"};
    const midi::DeviceInfo secondInfo{"thread-2","Thread output 2"};
    midi::Ports ports(engine.midiOut,factory,simulationClock,160ms);
    const unsigned initialSelection = midi::Output::all | midi::Output::clockBit;
    if (!ports.open(firstInfo,initialSelection,initial) ||
        !ports.setSplit(&secondInfo,{12,3,25},initialSelection,initial)) return 3;
    engine.setTempo(240);
    engine.setGain(-22);
    {
        Song song;
        song.enabled = true;
        song.length = Song::capacity;
        for (int scene = 0; scene < Song::capacity; ++scene) {
            for (int part = 0; part < 4; ++part) {
                const int value = (scene * 4 + part) % (Pattern::slots + 1);
                song.scenes[scene].clips[part] = value == Pattern::slots ? Scene::rest : value;
            }
            song.scenes[scene].duration = scene % 9 + 1;
            song.scenes[scene].carry = scene % 2 == 0;
        }
        engine.timeline.apply(song);
    }
    engine.play();

    std::atomic<bool> audioDone{false};
    std::atomic<bool> failed{false};
    std::atomic<std::uint64_t> audioMicros{0};
    std::atomic<std::uint64_t> totalFrames{0};
    std::atomic<std::uint64_t> totalBlocks{0};
    std::atomic<std::uint64_t> messageOps{0};

    const auto deadline = Timer::now() + duration;

    std::thread audio([&] {
        std::array<float, 1024> left{}, right{};
        float* outputs[]{left.data(), right.data()};
        constexpr int sizes[]{64, 97, 128, 257, 480, 512, 37, 1024, 333, 511};
        std::uint64_t frames = 0, blocks = 0;
        auto nextBlock = Timer::now();
        while (Timer::now() < deadline) {
            const int count = sizes[blocks % std::size(sizes)];
            const auto micros = frames * 1000000u / rate;
            engine.render(outputs, 2, count, -1, micros);
            const auto microsNow = (frames + std::uint64_t(count)) * 1000000u / rate;
            audioMicros.store(microsNow);
            simulatedMicros.store(microsNow,std::memory_order_relaxed);
            for (const auto* plane : outputs)
                for (int i = 0; i < count; ++i)
                    if (!std::isfinite(plane[i])) failed.store(true);
            frames += std::uint64_t(count);
            ++blocks;
            nextBlock += std::chrono::microseconds(count * 1000000 / rate);
            if (nextBlock > Timer::now())
                std::this_thread::sleep_until(nextBlock);
            else
                nextBlock = Timer::now();
        }
        totalFrames.store(frames);
        totalBlocks.store(blocks);
        audioDone.store(true);
    });

    std::thread message([&] {
        PatternEditor acidA(engine.bass[0]);
        PatternEditor acidB(engine.bass[1]);
        std::vector<std::unique_ptr<PatternEditor>> owned;
        std::vector<PatternEditor*> editors{&acidA, &acidB};
        for (int track = 0; track < 2; ++track)
            for (int row = 1; row < Poly::count; ++row) {
                owned.push_back(std::make_unique<PatternEditor>(engine.bass[track].lane(row)));
                editors.push_back(owned.back().get());
            }
        for (int kit = 0; kit < 2; ++kit)
            for (int row = 0; row < engine.kits[kit].size(); ++row) {
                owned.push_back(std::make_unique<PatternEditor>(engine.kits[kit].lanes[row].pattern));
                editors.push_back(owned.back().get());
            }
        unsigned rng = 0x51a7c3u;
        std::uint64_t iteration = 0;
        while (!audioDone.load(std::memory_order_relaxed)) {
            ++iteration;
            const int track = int(next(rng) % 4);
            constexpr int quantums[]{1, 4, 16, 64};
            engine.selectSlot(track, int(next(rng) % Pattern::slots), quantums[next(rng) % 4]);

            PatternEditor* editor = editors[next(rng) % editors.size()];
            const int index = int(next(rng) % Pattern::capacity);
            const bool drum = track >= 2;
            switch (next(rng) % 12) {
                case 0:
                case 1:
                case 2:
                case 3: {
                    const auto steps = editor->copy();
                    editor->edit(index, randomStep(rng, drum, index));
                    if (steps[index].enabled) editor->edit(index, steps[index]);
                    break;
                }
                case 4:
                    editor->undo();
                    break;
                case 5:
                    editor->redo();
                    break;
                case 6: {
                    auto steps = editor->copy();
                    steps[index] = randomStep(rng, drum, index);
                    editor->paste(steps);
                    break;
                }
                case 7: {
                    editor->beginDrag();
                    auto step = editor->copy()[index];
                    for (int i = 0; i < 4; ++i) {
                        ++step.note;
                        step.velocity = std::clamp(step.velocity + i, 1, 127);
                        editor->edit(index, step);
                    }
                    editor->endDrag();
                    break;
                }
                case 8:
                    editor->mutate(16 + int(next(rng) % 49), next(rng), 20 + int(next(rng) % 60), drum);
                    break;
                case 9:
                    if (next(rng) % 2) editor->paste(editor->copy());
                    else editor->restore();
                    break;
                case 10:
                    editor->clear();
                    break;
                default:
                    if (next(rng) % 3 == 0) editor->reset();
                    break;
            }
            if (iteration % 53 == 0) {
                auto* first = editors[next(rng) % editors.size()];
                auto* second = editors[next(rng) % editors.size()];
                auto steps = first->copy();
                steps[0].enabled = !steps[0].enabled;
                second->paste(steps);
                second->undo();
                second->redo();
            }
            if (iteration % 3 == 0) {
                auto& t = engine.tracks[track];
                t.setLength(1 + int(next(rng) % Pattern::capacity));
                t.gain.store(-36 + int(next(rng) % 31));
                t.pan.store(-100 + int(next(rng) % 201));
                t.muted.store(int(next(rng) & 1u));
                t.solo.store(next(rng) % 7 == 0 ? 1 : 0);
                t.resolution.store(int(next(rng) % 4));
                t.delaySend.store(int(next(rng) % 101));
                t.reverbSend.store(int(next(rng) % 101));
                if (iteration % 53 == 0) {
                    t.crunch.set(fx::Crunch::mix, int((iteration / 53) % 101));
                    const int k = int((iteration / 53) % 5);
                    const auto& spec = fx::Crunch::ranges[k];
                    const auto span = unsigned(spec.high - spec.low + 1);
                    t.crunch.set(fx::Crunch::Param(k),
                                 spec.low + int((iteration / 53 + unsigned(track)) % span));
                }
                if (iteration % 15 == 0) engine.bass[track % 2].toggle();
            }
            if (iteration % 5 == 0) engine.setTempo(60 + int(next(rng) % 241));
            if (iteration % 7 == 0) engine.setGain(-48 + int(next(rng) % 37));
            if (iteration % 11 == 0) engine.mute(next(rng) & 1u);
            if (iteration % 2 == 0) {
                const int effect = int(next(rng) % fx::count);
                engine.effects.values[effect].store(
                    fx::ranges[effect].low
                    + int(next(rng) % unsigned(fx::ranges[effect].high - fx::ranges[effect].low + 1)));
                engine.effects.division.store(1 + int(next(rng) % 4));
                engine.effects.bypass.store(next(rng) % 9 == 0 ? 1 : 0);
                engine.effects.lanes[effect][next(rng) % Clock::steps].store(
                    next(rng) % 3 == 0 ? fx::manual : int(next(rng) % 101));
                const int param = int(next(rng) % fx::bus::count);
                engine.effects.sound.set(fx::bus::Param(param),
                    range(rng, fx::bus::specs[param].low, fx::bus::specs[param].high));
            }
            if (iteration % 19 == 0) {
                auto settings = engine.effects.read();
                settings.bypass = (next(rng) & 1u) != 0;
                settings.division = 1 + int(next(rng) % 4);
                for (int i = 0; i < fx::count; ++i)
                    settings.values[i] = range(rng, fx::ranges[i].low, fx::ranges[i].high);
                settings.sound[next(rng) % fx::bus::count] = 40;
                engine.effects.apply(settings);
            }
            if (iteration % 17 == 0) {
                auto& kit = engine.kits[next(rng) % 2];
                const int row = int(next(rng) % kit.size());
                kit.lanes[row].setTone({range(rng, -12, 12), range(rng, 20, 200),
                                        range(rng, 0, 100), range(rng, 0, 90),
                                        (next(rng) & 1u) != 0});
            }
            if (iteration % 23 == 0) {
                const int param = int(next(rng) % acid::count);
                engine.bass[next(rng) % 2].synth.set(acid::Param(param),
                    range(rng, acid::ranges[param].low, acid::ranges[param].high));
            }
            if (iteration % 61 == 0) {
                auto& chipControls = engine.bass[next(rng) % 2].chip;
                chipControls.set(chip::on, int(next(rng) & 1u));
                chipControls.set(chip::wave, int(next(rng) % 8));
                chipControls.set(chip::clock, int(next(rng) & 1u));
                chipControls.set(chip::volume, int(next(rng) & 1u));
                chipControls.set(chip::fade, int(next(rng) % 101));
                chipControls.set(chip::arp, int(next(rng) % 7));
                chipControls.set(chip::speed, 1 + int(next(rng) % 6));
                chipControls.set(chip::filter, int(next(rng) & 1u));
            }
            // Every route change empties the queues. Alternate bursts of changes
            // with calm spells on full routing, so both devices must play.
            const bool calm = (iteration / 400) % 2 != 0;
            if (calm ? iteration % 400 == 0 : iteration % 41 == 0) {
                midi::Routing setup;
                setup.assign(int(next(rng) % 4), 1 + int(next(rng) % 16));
                setup.setOffset(range(rng, midi::Routing::earliest, midi::Routing::latest));
                constexpr unsigned masks[]{midi::Output::all | midi::Output::clockBit,
                                           midi::Output::all,
                                           midi::Output::all | midi::Output::clockBit,
                                           midi::Output::clockBit};
                const unsigned changing = next(rng) % 11 == 0 ? 0u : masks[next(rng) % 4];
                const unsigned selection = calm ? masks[0] : changing;
                if (!ports.route(selection, setup)) failed.store(true);
            }
            if (iteration % 17 == 0) {
                auto song = engine.timeline.read();
                song.enabled = ((iteration / 17) % 2) == 0;
                song.length = 1 + int(next(rng) % Song::capacity);
                for (int scene = 0; scene < Song::capacity; ++scene) {
                    song.scenes[scene].bars = 1 + scene % 3;
                    song.scenes[scene].duration = scene % 2 ? 1 + int(next(rng) % 23) : 0;
                    song.scenes[scene].carry = (next(rng) & 1u) != 0;
                    for (int part = 0; part < 4; ++part) {
                        const int value = int((iteration / 17 + scene * 4 + part) % (Pattern::slots + 1));
                        song.scenes[scene].clips[part] = value == Pattern::slots ? Scene::rest : value;
                    }
                }
                engine.timeline.apply(song);
            }
            if (iteration % 1009 == 0) {
                engine.stop();
                engine.play();
            }
            std::this_thread::sleep_for(std::chrono::microseconds(500));
        }
        messageOps.store(iteration);
    });

    message.join();
    audio.join();
    ports.close();
    const auto frames = totalFrames.load();
    const auto blocks = totalBlocks.load();
    const auto operations = messageOps.load();
    const auto messages = std::uint64_t(firstState->sent.load() + secondState->sent.load());
    const auto clocks = std::uint64_t(firstState->clocks.load() + secondState->clocks.load());
    if (firstState->bad.load() || secondState->bad.load()) failed.store(true);
    std::printf("engine_threads: %llu frames in %llu blocks, %llu editor/mixer operations, "
                "%llu MIDI messages (%llu clocks)\n",
                static_cast<unsigned long long>(frames), static_cast<unsigned long long>(blocks),
                static_cast<unsigned long long>(operations), static_cast<unsigned long long>(messages),
                static_cast<unsigned long long>(clocks));
    if (failed.load() || audioDone.load() == false) {
        std::fprintf(stderr, "engine_threads: invalid output or MIDI message\n");
        return 1;
    }
    if (blocks == 0 || operations == 0 || messages == 0 || clocks == 0 ||
        firstState->sent.load() == 0 || secondState->sent.load() == 0) {
        std::fprintf(stderr, "engine_threads: insufficient concurrent activity\n");
        return 1;
    }
    {
        // A blocked device is abandoned after the bound, returns later and
        // closes itself while a newer pair is already using fresh queues.
        midi::Output output;
        ThreadFactory blockFactory;
        blockFactory.add("good","Good output");
        blockFactory.add("bad","Blocked output");
        blockFactory.add("fresh","Fresh output");
        auto good = blockFactory.state("good");
        auto bad = blockFactory.state("bad");
        auto fresh = blockFactory.state("fresh");
        const midi::DeviceInfo goodInfo{"good","Good output"};
        const midi::DeviceInfo badInfo{"bad","Blocked output"};
        const midi::DeviceInfo freshInfo{"fresh","Fresh output"};
        const unsigned selection = midi::Output::all | midi::Output::clockBit;
        midi::Routing routing;
        midi::Ports blockPorts(output,blockFactory,steadyClockMicros,40ms);
        if (!blockPorts.open(goodInfo,selection,routing) ||
            !blockPorts.setSplit(&badInfo,{12,3},selection,routing)) return 4;
        output.block(output.epoch(),steadyClockMicros()-40000,rate,480,15,true,{1,1});
        output.frame(0,120,false);
        output.synth(0,0,{55,98,100,true});
        output.drum(2,drums::kick,101);
        const auto blockDeadline = Timer::now() + std::chrono::seconds(2);
        while (bad->sent.load() < 3 && Timer::now() < blockDeadline)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        if (bad->sent.load() < 3) return 5;
        bad->setBlockOnNext();
        output.drum(2,drums::snare,90);
        if (!bad->waitEntered()) return 6;
        const auto begin = Timer::now();
        blockPorts.close();
        if (Timer::now() - begin > std::chrono::milliseconds(700)) return 7;
        if (bad->closes.load() != 0) return 8;
        if (!blockPorts.open(freshInfo,selection,routing)) return 9;
        output.block(output.epoch(),steadyClockMicros()-40000,rate,480,15,true,{1,1});
        output.frame(0,120,false);
        output.synth(0,0,{60,90,100,true});
        const auto freshDeadline = Timer::now() + std::chrono::seconds(2);
        while (fresh->sent.load() < 3 && Timer::now() < freshDeadline)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        if (fresh->sent.load() < 3) return 10;
        bad->release();
        const auto closeDeadline = Timer::now() + std::chrono::seconds(2);
        while (bad->closes.load() != 1 && Timer::now() < closeDeadline)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        if (bad->closes.load() != 1) return 11;
        if (fresh->sent.load() != 3) return 12;
        if (bad->bad.load() || fresh->bad.load()) return 13;
        blockPorts.close();
        if (fresh->closes.load() != 1 || good->closes.load() != 1) return 14;
    }
    if (wholePatternStress() != 0) return 15;
    return 0;
}
