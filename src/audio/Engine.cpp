#include "Engine.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace fb {
Engine::Engine() {
    setGain(defaultGain);
    auto& lead = bass[1];
    lead.synth.set(acid::square, 1);
    lead.synth.set(acid::cutoff, 750);
    lead.synth.set(acid::decay, 96);
    lead.synth.set(acid::level, 52);
    Pattern::Steps notes{};
    notes[1] = {55, 96, 46, true};
    notes[3] = {58, 99, 50, true, true, true};
    notes[4] = {60, 110, 42, true};
    notes[6] = {55, 94, 38, true};
    notes[10] = {51, 102, 65, true};
    notes[11] = {55, 94, 50, true, false, true};
    notes[12] = {58, 98, 36, true};
    notes[14] = {53, 105, 50, true, true};
    lead.pattern.loadStarter(notes);
}

void Engine::selectSlot(int track, int slot) noexcept {
    if (track < 0 || track >= 4 || slot < 0 || slot >= Pattern::slots)
        return;
    if (track < 2)
        bass[track].pattern.editing = slot;
    else
        for (auto& lane : kits[track - 2].lanes)
            lane.pattern.editing = slot;
    tracks[track].slot.store(slot);
}

void Engine::resetTracks() noexcept {
    cursor.fill(-1);
    timeline.position.store(-1);
    for (size_t i = 0; i < tracks.size(); ++i) {
        tracks[i].position.store(0);
        playingSlot[i] = tracks[i].selected();
    }
    for (size_t i = 0; i < voices.size(); ++i) {
        voices[i].reset(bass[i].synth.read());
        kits[i].reset();
    }
    active = {};
    gated = {};
    edge = 0;
}

void Engine::updatePatch(size_t index) noexcept {
    auto patch = manual[index];
    const auto& group = active[index];
    if (group.enabled) {
        if (group.lockA >= 0) patch[acid::cutoff] = 40 * std::pow(250.0, group.lockA * 0.01);
        if (group.lockB >= 0) patch[acid::resonance] = group.lockB;
    }
    voices[index].setPatch(patch);
}

void Engine::triggerBass(size_t index, int slice) noexcept {
    auto note = active[index];
    if (slice != 0 && !note.fires(slice)) return;
    repeat[index] = slice * note.ratchets / 12;
    note.slide &= repeat[index] == note.ratchets - 1;
    gated[index] = note.enabled && !note.slide;
    voices[index].trigger(note);
}

void Engine::advanceTracks() noexcept {
    if (clock.step() == 0 && timeline.advance(edge == 0)) cursor.fill(-1);
    for (size_t i = 0; i < tracks.size(); ++i) {
        const int slot = timeline.clip(int(i), tracks[i].selected());
        tracks[i].sounding.store(slot);
        if (slot == Scene::rest) {
            playingSlot[i] = slot;
            tracks[i].position.store(-1);
            continue;
        }
        if (slot != playingSlot[i])
            cursor[i] = -1;
        playingSlot[i] = slot;
        if (++cursor[i] >= tracks[i].lengths[slot].load())
            cursor[i] = 0;
        tracks[i].position.store(cursor[i]);
    }
    const unsigned key = unsigned(seed.load());
    for (size_t i = 0; i < voices.size(); ++i) {
        active[i] = playingSlot[i] == Scene::rest ? Step{} : bass[i].pattern.get(cursor[i], playingSlot[i]).decide(key, edge, int(i), 0);
        updatePatch(i);
        triggerBass(i, 0);
        if (playingSlot[i + 2] == Scene::rest) kits[i].rest();
        else kits[i].trigger(cursor[i + 2], playingSlot[i + 2], key, edge);
    }
    rack.edge(effects, clock.step(), edge == 0);
    ++edge;
}

void Engine::stop() noexcept {
    midiIn.arm(false);
    // Writers only. Invalidate the previous run even if Play follows immediately.
    auto old = command.load();
    while (!command.compare_exchange_weak(old, (old + 2u) & ~1u)) {}
}

void Engine::setTempo(int bpm) noexcept {
    tempo.store(std::clamp(bpm, Clock::minBpm, Clock::maxBpm));
}

void Engine::setGain(int db) noexcept {
    db = std::clamp(db, minGain, maxGain);
    masterDb.store(db);
    level.store(std::pow(10.f, db / 20.f));
}

void Engine::prepare(int sampleRate) noexcept {
    stop();
    rate = std::clamp(sampleRate, 8000, 768000);
    clock.prepare(rate);
    rack.prepare(rate);
    for (size_t i = 0; i < voices.size(); ++i) {
        voices[i].prepare(rate, bass[i].synth.read());
        kits[i].prepare(rate);
    }
    resetTracks();
    lastSample = restartTail = {};
    for (auto& t : tracks) t.peak.store(0);
    tailFrames = 0;
    phase = 0;
    increment = 440.0 / rate;
    rampLength = (rate + 100) / 200;
    remaining = 0;
    amplitude = target = delta = 0;
    currentStep.store(0);
    heldPeak.store(0);
}

static void publishPeak(std::atomic<float>& meter, float value) noexcept {
    float held = meter.load();
    if (value > held && !meter.compare_exchange_strong(held, value))
        meter.store(value);
}

bool Engine::follow(midi::Input::State s, int frames) noexcept {
    if (s.serial != serial) {
        serial = s.serial;
        pulses = windowPulse = budget = 0;
        windowFrames = silence = 0;
        speed = tempo.load() * 50;
        clock.stop();
        clockBpm.store(0);
    }
    if (!s.playing) {
        silence = windowFrames = 0;
        windowPulse = pulses;
        return false;
    }
    if (s.pulses != pulses) {
        const auto count = s.pulses - pulses;
        // The first F8 is the origin. Discard excess backlog after a stalled device.
        const auto pulse = std::uint64_t(125 * rate);
        budget = std::min<std::uint64_t>(pulse * 24, budget + pulse * (count - (pulses == 0)));
        if (!pulses) {
            windowPulse = s.pulses;
            windowFrames = 0;
        } else if (s.pulses >= windowPulse + 6 && windowFrames > 0) {
            const auto units = (s.pulses - windowPulse) * pulse;
            const int estimate = int(std::clamp<std::uint64_t>((units + windowFrames / 2) / windowFrames,
                                                   Clock::minBpm * 50, Clock::maxBpm * 50));
            speed = clockBpm.load() ? (speed * 3 + estimate + 2) / 4 : estimate;
            clockBpm.store((speed + 25) / 50);
            windowPulse = s.pulses;
            windowFrames = 0;
        }
        pulses = s.pulses;
        silence = 0;
    } else if (silence >= rate / 2) {
        // A fresh pulse invalidates this timeout. Consume it next block without a mute ramp.
        if (!midiIn.timeout(s)) return pulses != 0 && midiIn.read().playing;
        silence = windowFrames = 0;
        windowPulse = pulses;
        clockBpm.store(0);
        return false;
    }
    silence += frames;
    windowFrames += frames;
    return pulses != 0;
}

void Engine::render(float* const* outputs, int channels, int frames, int stem) noexcept {
    const auto request = command.load();
    const auto sync = midiIn.read();
    if (generation != (request >> 1)) {
        generation = request >> 1;
        serial = pulses = budget = windowPulse = 0;
        silence = windowFrames = 0;
        speed = tempo.load() * 50;
        clockBpm.store(0);
        clock.stop();
    }
    const bool running = sync.enabled ? follow(sync, frames) : (request & 1u) != 0;
    std::array<Stereo, 4> targets{};
    std::array<float, 4> peaks{};
    std::array<bool, 4> solo{};
    bool soloing = false;
    for (size_t i = 0; i < tracks.size(); ++i) {
        solo[i] = tracks[i].solo.load();
        soloing |= solo[i];
    }
    for (size_t i = 0; i < tracks.size(); ++i) {
        auto& t = tracks[i];
        if (t.muted.load() || (soloing && !solo[i])) continue;
        const float gain = std::pow(10.f, std::clamp(t.gain.load(), -60, 6) / 20.f);
        const float pan = std::clamp(t.pan.load(), -100, 100) / 100.f;
        targets[i] = {gain * std::min(1.f, 1 - pan), gain * std::min(1.f, 1 + pan)};
    }
    const float monitorMix = float(testTone.load());
    if (running && clock.frame() == 0) {
        resetTracks();
        restartTail = lastSample;
        tailFrames = lastSample == Stereo{} ? 0 : rampLength;
        gains = targets;
        blend = monitorMix;
        phase = 0;
    }
    if (running)
        clock.play();
    for (size_t i = 0; i < voices.size(); ++i) {
        manual[i] = bass[i].synth.read();
        updatePatch(i);
    }
    const int bpm = sync.enabled ? (speed + 25) / 50 : tempo.load();
    clock.setTempo(bpm);
    clock.setSwing(swing.load());
    rack.block(effects, bpm);
    const float next = running && !muted.load() ? level.load() : 0.f;
    if (next != target) {
        target = next;
        remaining = rampLength;
        delta = (target - amplitude) / rampLength;
    }

    float peakValue = 0;
    for (int i = 0; i < frames; ++i) {
        int units = -1;
        if (sync.enabled && running) {
            // Recover late pulses gradually. Never advance past confirmed musical time.
            const int catchup = budget > std::uint64_t(125 * rate) ? speed / 2 : 0;
            units = int(std::min<std::uint64_t>(budget, speed + catchup));
            budget -= units;
        }
        if (running && clock.tick(units)) advanceTracks();
        for (size_t j = 0; j < voices.size(); ++j) {
            if (running && clock.slice() > 0) {
                triggerBass(j, clock.slice());
                kits[j].repeat(clock.slice());
            }
            const auto& step = active[j];
            const bool onset = clock.slice() >= 0 && step.fires(clock.slice());
            if (running && gated[j] && !onset && clock.pastGate(step.gate, repeat[j], step.ratchets)) {
                voices[j].release();
                gated[j] = false;
            }
        }
        if (remaining > 0)
            amplitude = --remaining == 0 ? target : amplitude + delta;
        Stereo value{};
        if (running || amplitude > 0) {
            const float stepSize = 1.f / rampLength;
            blend += std::clamp(monitorMix - blend, -stepSize, stepSize);
            Stereo mix{};
            for (size_t j = 0; j < gains.size(); ++j) {
                const float source = j < 2 ? voices[j].next() : kits[j - 2].next() * 0.85f;
                for (int side = 0; side < 2; ++side) {
                    auto& gain = gains[j][side];
                    gain += std::clamp(targets[j][side] - gain, -stepSize, stepSize);
                    const float sample = source * gain;
                    peaks[j] = std::max(peaks[j], std::abs(sample));
                    mix[side] += sample;
                    if (stem == int(j)) value[side] = sample;
                }
            }
            if (stem < 0) mix = rack.process(mix);
            const float sine = blend > 0 ? float(std::sin(phase * 2 * std::numbers::pi)) : 0.f;
            phase += increment;
            if (phase >= 1.0)
                phase -= 1.0;
            const float tail = tailFrames > 0 ? float(--tailFrames) / rampLength : 0;
            for (int side = 0; side < 2; ++side) {
                const float wet = amplitude * std::lerp(std::tanh(mix[side]), sine, blend);
                if (stem < 0) value[side] = std::lerp(wet, restartTail[side], tail);
            }
        } else {
            tailFrames = 0;
        }
        lastSample = value;
        peakValue = std::max({peakValue, std::abs(value[0]), std::abs(value[1])});
        for (int ch = 0; ch < channels; ++ch)
            if (outputs[ch] != nullptr)
                outputs[ch][i] = channels == 1 ? (value[0] + value[1]) * 0.5f : value[ch % 2];
    }
    if (!running)
        for (auto& track : tracks)
            track.position.store(0);
    currentStep.store(clock.step());
    // Only the UI can change this between load and CAS, and only to zero.
    publishPeak(heldPeak, peakValue);
    for (size_t j = 0; j < tracks.size(); ++j)
        publishPeak(tracks[j].peak, peaks[j]);
}
}
