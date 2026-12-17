#include "audio/Engine.h"
#include "midi/Output.h"
#include "midi/Split.h"
#include "sequencer/PatternEditor.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <thread>
#include <vector>

namespace {
using namespace fb;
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
    engine.midiOut.route(midi::Output::all | midi::Output::clockBit, initial);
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
    std::atomic<std::uint64_t> midiMessages{0};
    std::atomic<std::uint64_t> clockMessages{0};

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
            audioMicros.store((frames + std::uint64_t(count)) * 1000000u / rate);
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

    std::thread midiWorker([&] {
        midi::Routing workerRouting;
        workerRouting.setOffset(0);
        midi::SplitSender sender(midi::PortMap(workerRouting, {12, 3, 25}));
        bool bad = false;
        auto send = [&](unsigned targets, midi::Output::Message message) {
            if (targets == 0 || targets > 3) bad = true;
            midiMessages.fetch_add(1);
            if (message.status == 0xf8) clockMessages.fetch_add(1);
            if (message.status >= 0xf0) {
                if (message.status != 0xfa && message.status != 0xf8 && message.status != 0xfc)
                    bad = true;
                return;
            }
            const int kind = message.status & 0xf0;
            if ((kind != 0x80 && kind != 0x90) || message.status > 0x9f || message.velocity > 127)
                bad = true;
        };
        while (!audioDone.load(std::memory_order_relaxed)) {
            sender.pump(engine.midiOut, audioMicros.load(std::memory_order_relaxed), send);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        sender.pump(engine.midiOut, ~midi::Output::Time{}, send);
        sender.flush(send);
        if (bad) failed.store(true);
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
            if (iteration % 41 == 0) {
                midi::Routing setup;
                setup.assign(int(next(rng) % 4), 1 + int(next(rng) % 16));
                setup.setOffset(range(rng, midi::Routing::earliest, midi::Routing::latest));
                constexpr unsigned masks[]{midi::Output::all | midi::Output::clockBit,
                                           midi::Output::all,
                                           midi::Output::all | midi::Output::clockBit,
                                           midi::Output::clockBit};
                const unsigned selection = next(rng) % 11 == 0 ? 0u : masks[next(rng) % 4];
                engine.midiOut.route(selection, setup);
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
    midiWorker.join();

    const auto frames = totalFrames.load();
    const auto blocks = totalBlocks.load();
    const auto operations = messageOps.load();
    const auto messages = midiMessages.load();
    const auto clocks = clockMessages.load();
    std::printf("engine_threads: %llu frames in %llu blocks, %llu editor/mixer operations, "
                "%llu MIDI messages (%llu clocks)\n",
                static_cast<unsigned long long>(frames), static_cast<unsigned long long>(blocks),
                static_cast<unsigned long long>(operations), static_cast<unsigned long long>(messages),
                static_cast<unsigned long long>(clocks));
    if (failed.load() || audioDone.load() == false) {
        std::fprintf(stderr, "engine_threads: invalid output or MIDI message\n");
        return 1;
    }
    if (blocks == 0 || operations == 0 || messages == 0 || clocks == 0) {
        std::fprintf(stderr, "engine_threads: insufficient concurrent activity\n");
        return 1;
    }
    return 0;
}
