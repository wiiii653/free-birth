#include "Engine.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace fb {
namespace {
constexpr unsigned mailboxIndexMask = 3u;
constexpr unsigned mailboxFresh = 4u;
}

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
    for (int t = 0; t < 4; ++t) {
        tracks[t].publication.notify = &Engine::publishNotify;
        tracks[t].publication.context = this;
        tracks[t].publication.track = t;
    }
    for (int t = 0; t < 2; ++t)
        for (int row = 0; row < Poly::count; ++row)
            bass[t].lane(row).attach(&tracks[t].publication);
    for (int kit = 0; kit < 2; ++kit)
        for (int row = 0; row < static_cast<int>(drums::rows); ++row)
            kits[kit].lanes[row].pattern.attach(&tracks[2 + kit].publication);
    initializeAudible();
}

void Engine::publishNotify(void* context, int track, int slot) noexcept {
    if (context)
        static_cast<Engine*>(context)->publishSlot(track, slot);
}

void Engine::initializeAudible() noexcept {
    for (int t = 0; t < 2; ++t) {
        auto& bank = audibleBass[t];
        for (int slot = 0; slot < Pattern::slots; ++slot) {
            bank.mailbox[slot].store(2u, std::memory_order_relaxed);
            bank.reader[slot] = 0;
            bank.writer[slot] = 1;
            for (int copy = 0; copy < 3; ++copy) {
                auto& dest = bank.buffers[slot][copy];
                for (int row = 0; row < Poly::count; ++row)
                    bass[t].lane(row).copySlot(slot, dest.word[row].data(), dest.lock[row].data());
                dest.length = tracks[t].lengths[slot].load(std::memory_order_relaxed);
            }
        }
    }
    for (int k = 0; k < 2; ++k) {
        auto& bank = audibleKits[k];
        const int rows = kits[k].size();
        for (int slot = 0; slot < Pattern::slots; ++slot) {
            bank.mailbox[slot].store(2u, std::memory_order_relaxed);
            bank.reader[slot] = 0;
            bank.writer[slot] = 1;
            for (int copy = 0; copy < 3; ++copy) {
                auto& dest = bank.buffers[slot][copy];
                for (int row = 0; row < rows; ++row)
                    kits[k].lanes[row].pattern.copySlot(slot, dest.word[row].data(), dest.lock[row].data());
                dest.length = tracks[2 + k].lengths[slot].load(std::memory_order_relaxed);
            }
        }
    }
}

void Engine::publishSlot(int track, int slot) noexcept {
    if (track < 0 || track >= 4 || slot < 0 || slot >= Pattern::slots)
        return;
    const int length = tracks[track].lengths[slot].load(std::memory_order_relaxed);
    if (track < 2) {
        auto& bank = audibleBass[track];
        const unsigned back = bank.writer[slot];
        auto& dest = bank.buffers[slot][back];
        for (int row = 0; row < Poly::count; ++row)
            bass[track].lane(row).copySlot(slot, dest.word[row].data(), dest.lock[row].data());
        dest.length = length;
        const unsigned old = bank.mailbox[slot].exchange(back | mailboxFresh, std::memory_order_acq_rel);
        bank.writer[slot] = static_cast<unsigned char>(old & mailboxIndexMask);
    } else {
        auto& bank = audibleKits[track - 2];
        const unsigned back = bank.writer[slot];
        auto& dest = bank.buffers[slot][back];
        const int rows = kits[track - 2].size();
        for (int row = 0; row < rows; ++row)
            kits[track - 2].lanes[row].pattern.copySlot(slot, dest.word[row].data(), dest.lock[row].data());
        dest.length = length;
        const unsigned old = bank.mailbox[slot].exchange(back | mailboxFresh, std::memory_order_acq_rel);
        bank.writer[slot] = static_cast<unsigned char>(old & mailboxIndexMask);
    }
}

void Engine::latchAudible() noexcept {
    auto latch = [](auto& bank) noexcept {
        for (int slot = 0; slot < Pattern::slots; ++slot) {
            if ((bank.mailbox[slot].load(std::memory_order_acquire) & mailboxFresh) == 0)
                continue;
            const unsigned front = bank.reader[slot];
            const unsigned old = bank.mailbox[slot].exchange(front, std::memory_order_acq_rel);
            bank.reader[slot] = static_cast<unsigned char>(old & mailboxIndexMask);
        }
    };
    for (auto& bank : audibleBass) latch(bank);
    for (auto& bank : audibleKits) latch(bank);
}

int Engine::audibleLength(int track, int slot) const noexcept {
    if (track < 0 || track >= 4 || slot < 0 || slot >= Pattern::slots)
        return 0;
    return track < 2 ? bassSlot(track, slot).length : kitSlot(track - 2, slot).length;
}

Step Engine::audibleStep(int track, int slot, int row, int step) const noexcept {
    if (track < 0 || track >= 4 || slot < 0 || slot >= Pattern::slots
        || row < 0 || step < 0 || step >= Pattern::capacity)
        return {};
    if (track < 2) {
        if (row >= Poly::count) return {};
        const auto& source = bassSlot(track, slot);
        return Pattern::unpack(Pattern::Packed{source.word[row][step], source.lock[row][step]});
    }
    if (row >= kits[track - 2].size()) return {};
    const auto& source = kitSlot(track - 2, slot);
    return Pattern::unpack(Pattern::Packed{source.word[row][step], source.lock[row][step]});
}

void Engine::selectSlot(int track, int slot, int quantum) noexcept {
    if (track < 0 || track >= 4 || slot < 0 || slot >= Pattern::slots)
        return;
    if (track < 2)
        for (int r = 0; r < Poly::count; ++r) bass[track].lane(r).editing = slot;
    else
        for (auto& lane : kits[track - 2].lanes)
            lane.pattern.editing = slot;
    if (quantum != 4 && quantum != 16 && quantum != 64) quantum = 1;
    tracks[track].slot.store((quantum << Track::slotBits) | slot);
}

void Engine::resetTracks() noexcept {
    cursor.fill(-1);
    timeline.position.store(-1);
    for (size_t i = 0; i < tracks.size(); ++i) {
        tracks[i].position.store(0);
        playingSlot[i] = tracks[i].selected();
    }
    for (size_t i = 0; i < voices.size(); ++i) {
        trim[i] = parts[i] > 1 ? 0.5f : 1.f;
        manualChip[i] = bass[i].chip.read();
        for (auto& v : voices[i]) v.reset(bass[i].synth.read(), manualChip[i]);
        kits[i].reset();
        chords[i] = {};
    }
    active = {};
    seq = {};
    edge = origin = 0;
    for (auto& crunch : crunches) crunch.reset();
}

acid::Patch Engine::patched(size_t index, int row) const noexcept {
    auto patch = manual[index];
    const auto& group = active[index][row];
    if (group.enabled) {
        if (group.lockA >= 0) patch[acid::cutoff] = 40 * std::pow(250.0, group.lockA * 0.01);
        if (group.lockB >= 0) patch[acid::resonance] = group.lockB;
        if (group.lockC >= 0) patch[acid::decay] = 20 * std::pow(60.0, group.lockC * 0.01);
        if (group.lockD >= 0) patch[acid::depth] = group.lockD;
        if (group.lockE >= 0) patch[acid::accent] = group.lockE;
    }
    return patch;
}

void Engine::updatePatch(size_t index, int row) noexcept {
    voices[index][row].setPatch(patched(index, row));
    voices[index][row].setChip(manualChip[index]);
}

bool Engine::chordMode(size_t index) const noexcept {
    if (index >= chords.size()) return false;
    const auto& values = manualChip[index].values;
    return values[chip::on] != 0 && values[chip::arp] == 6 && parts[index] > 1;
}

void Engine::chordClear(size_t track, bool releaseVoice) noexcept {
    if (track >= chords.size()) return;
    chords[track] = {};
    if (releaseVoice) voices[track][0].release();
}

void Engine::chordSelect(size_t track, bool force) noexcept {
    auto& c = chords[track];
    std::array<int, Poly::count> order{};
    int count = 0;
    for (int row = 0; row < Poly::count; ++row)
        if (c.gated[row]) order[count++] = row;
    if (count == 0) {
        if (c.lastRow >= 0) voices[track][0].release();
        c.lastRow = -1;
        c.age = 0;
        return;
    }
    for (int a = 1; a < count; ++a) {
        const int row = order[a];
        int b = a;
        while (b > 0) {
            const int prev = order[b - 1];
            if (c.notes[prev].note < c.notes[row].note
                || (c.notes[prev].note == c.notes[row].note && prev < row)) break;
            order[b] = prev;
            --b;
        }
        order[b] = row;
    }
    const int speedSetting = std::clamp(manualChip[track].values[chip::speed], 1, 6);
    const std::int64_t span = std::max<std::int64_t>(1, std::int64_t(speedSetting) * chip::frameFrames(rate));
    const int row = order[int((c.age / span) % count)];
    if (!force && row == c.lastRow) return;
    auto& voice = voices[track][0];
    voice.setPatch(patched(track, row));
    voice.setChip(manualChip[track]);
    Step step = c.notes[row];
    step.slide = false;
    if (c.lastRow < 0) voice.trigger(step);
    else voice.chordChange(step);
    c.lastRow = row;
}

void Engine::chordAdd(size_t track, int row, const Step& step) noexcept {
    if (track >= chords.size() || row < 0 || row >= Poly::count) return;
    auto& c = chords[track];
    if (!step.enabled) {
        chordRemove(track, row);
        return;
    }
    bool empty = true;
    for (bool gated : c.gated) empty = empty && !gated;
    c.gated[row] = true;
    c.notes[row] = step;
    if (empty) {
        c.age = 0;
        c.lastRow = -1;
    }
    chordSelect(track, true);
}

void Engine::chordRemove(size_t track, int row) noexcept {
    if (track >= chords.size() || row < 0 || row >= Poly::count) return;
    auto& c = chords[track];
    if (!c.gated[row]) return;
    c.gated[row] = false;
    bool any = false;
    for (bool gated : c.gated) any = any || gated;
    if (!any) {
        c.age = 0;
        c.lastRow = -1;
        voices[track][0].release();
        if (!chordMode(track)) c.engaged = false;
        return;
    }
    chordSelect(track, true);
}

void Engine::advanceTracks(int stem) noexcept {
    const bool sceneStart = timeline.advance(edge == 0, clock.step() == 0);
    const bool starting = take.begin(clock.step() == 0);
    const bool reset = sceneStart || starting;
    if (starting) origin = edge;
    const bool song = timeline.position.load() >= 0;
    const auto elapsed = edge - origin;
    cycle.store(int(elapsed % 64));
    const auto now = Groove::Time(edge) * Clock::ticks;
    for (size_t i = 0; i < tracks.size(); ++i) {
        const int request = tracks[i].slot.load();
        const int quantum = std::max(1, request >> Track::slotBits);
        const int slot = song ? timeline.clip(int(i), 0)
                              : reset || elapsed % quantum == 0 ? request & Track::slotMask : playingSlot[i];
        const int span = Groove::period(tracks[i].resolution.load());
        auto& s = seq[i];
        if (edge == 0 || reset || slot != playingSlot[i] || span != s.span) {
            cursor[i] = -1;
            playingSlot[i] = slot;
            tracks[i].sounding.store(slot);
            s = {};
            s.span = span;
            s.ordinal = elapsed;
            s.nominal = s.preview = s.next = now;
            if (slot == Scene::rest) {
                s.next = Groove::never;
                tracks[i].position.store(-1);
                if (i < 2) {
                    active[i] = {};
                    for (int r = 0; r < parts[i]; ++r) {
                        midiOut.release(int(i),r);
                        updatePatch(i,r);
                        if (player.track != int(i) || !player.holding(r)) voices[i][r].release();
                    }
                }
            }
        }
    }
    take.capture(playingSlot);
    rack.edge(effects, clock.step(), edge == 0);
    if (stem < 0) sends.edge(effects, clock.step(), edge == 0);
    ++edge;
}

unsigned Engine::dispatch(size_t i, Groove::Time now) noexcept {
    auto& s = seq[i];
    const int slot = playingSlot[i];
    if (slot < 0 || slot >= Pattern::slots) return 0;
    const bool acidTrack = i < 2;
    const int count = acidTrack ? parts[i] : kits[i - 2].size();
    if (now >= s.preview) {
        const bool first = cursor[i] < 0;
        s.pending = cursor[i] + 1;
        const int length = acidTrack ? bassSlot(int(i), slot).length : kitSlot(int(i) - 2, slot).length;
        if (s.pending >= length) s.pending = 0;
        const unsigned key = unsigned(seed.load());
        const bool observing = playbackObserver != nullptr;
        std::array<Pattern::Packed, static_cast<int>(drums::rows)> observedRows{};
        for (int row = 0; row < count; ++row) {
            const Step raw = [&]() noexcept {
                if (acidTrack) {
                    const auto& source = bassSlot(int(i), slot);
                    return Pattern::unpack(Pattern::Packed{source.word[row][s.pending],
                                                           source.lock[row][s.pending]});
                }
                const auto& source = kitSlot(int(i) - 2, slot);
                return Pattern::unpack(Pattern::Packed{source.word[row][s.pending],
                                                       source.lock[row][s.pending]});
            }();
            if (observing) observedRows[row] = Pattern::pack(raw);
            const auto step = raw.decide(key, s.ordinal, int(i), row);
            s.lanes[row].schedule(step, s.nominal, s.span, first);
            if (first && acidTrack && s.lanes[row].onset > now) {
                midiOut.release(int(i),row);
                if (!(player.track == int(i) && player.holding(row))) voices[i][row].release();
            }
        }
        if (observing)
            playbackObserver(playbackContext, int(i), slot, s.pending, length,
                             observedRows.data(), count);
        ++s.ordinal;
        s.preview = s.nominal + s.span - s.span * 12 / 100;
    }
    if (now >= s.nominal) {
        cursor[i] = s.pending;
        tracks[i].position.store(s.pending);
        s.nominal += s.span;
    }
    s.next = std::min(s.nominal, s.preview);
    if (acidTrack) {
        for (int row = 0; row < count; ++row) {
            const bool held = player.track == int(i) && player.holding(row);
            auto& lane = s.lanes[row];
            auto& voice = voices[i][row];
            if (lane.fire(now, s.span, true)) {
                auto step = lane.active;
                if (!held) active[i][row] = step;
                if (lane.hits == 1) updatePatch(i,row);
                step.slide &= lane.hits == step.ratchets;
                midiOut.synth(int(i),row,step);
                const bool chord = chordMode(i) || chords[i].engaged;
                if (!held) {
                    if (chord) {
                        if (!chords[i].engaged) {
                            chords[i] = {};
                            chords[i].engaged = true;
                            for (auto& v : voices[i])
                                v.reset(bass[i].synth.read(), manualChip[i]);
                        }
                        chordAdd(i, row, step);
                    } else voice.trigger(step);
                }
            } else if (now >= lane.release) {
                midiOut.release(int(i),row);
                if (!held) {
                    if (chords[i].engaged) chordRemove(i, row);
                    else voice.release();
                }
                lane.release = Groove::never;
            }
            s.next = std::min(s.next,lane.next());
        }
        return 0;
    }
    unsigned mask = 0;
    std::array<Step, drums::rows> hits;
    for (int r = 0; r < count; ++r) {
        auto& lane = s.lanes[r];
        if (lane.fire(now, s.span, false) && lane.active.enabled) {
            hits[r] = lane.active;
            mask |= 1u << r;
        }
        s.next = std::min(s.next, lane.next());
    }
    if (mask) {
        kits[i - 2].playHits(hits, mask);
        if (midiOut.enabled())
            for (int r = 0; r < count; ++r)
                if ((mask & (1u << r)) && !(r == drums::open && (mask & (1u << drums::closed))))
                    midiOut.drum(int(i),r,hits[r].velocity);
    }
    return mask;
}

void Engine::playNote(midi::Player::Event event, Groove::Time now, bool capture) noexcept {
    const int t = player.track;
    if (t < 0 || t >= 4) return;
    auto& s = seq[t];
    const bool ready = capture && playingSlot[t] == tracks[t].selected() && timeline.position.load() < 0;
    const int slot = playingSlot[t] >= 0 && playingSlot[t] < Pattern::slots
                     ? playingSlot[t] : tracks[t].selected();
    const int row = player.process(event,ready ? cursor[t] : -1,audibleLength(t,slot),
                                   s.span,now,s.nominal,t < 2 ? parts[t] : 1);
    if (row < 0) return;
    if (t < 2) {
        if (chordMode(t) || chords[t].engaged) {
            if (event.velocity) {
                active[t][row] = {};
                if (!chords[t].engaged) {
                    chords[t] = {};
                    chords[t].engaged = true;
                    for (auto& v : voices[t])
                        v.reset(bass[t].synth.read(), manualChip[t]);
                }
                chordAdd(t, row, {event.note, event.velocity, 100, true});
            } else if (chords[t].engaged) {
                chordRemove(t, row);
            }
        } else if (event.velocity) {
            active[t][row] = {};
            voices[t][row].release();
            voices[t][row].setPatch(manual[t]);
            voices[t][row].setChip(manualChip[t]);
            voices[t][row].trigger({event.note, event.velocity, 100, true});
        } else voices[t][row].release();
    } else if (event.velocity) {
        std::array<Step, drums::rows> hits{};
        hits[row] = {36, event.velocity, 100, true};
        kits[t - 2].playHits(hits, 1u << row);
        player.preview = std::max(player.preview, kits[t - 2].sampleFrames(row));
    }
}

void Engine::stop() noexcept {
    listen.stop();
    player.disarm();
    player.cancel();
    take.end();
    gestures.store(0);
    midiIn.arm(false);
    // Writers only. Invalidate the previous run even if Play follows immediately.
    auto old = command.load();
    while (!command.compare_exchange_weak(old, (old + 2u) & ~1u)) {}
    midiOut.cancel();
}

void Engine::setTempo(int bpm) noexcept {
    tempo.store(std::clamp(bpm, Clock::minBpm, Clock::maxBpm));
}

void Engine::setGain(int db) noexcept {
    db = std::clamp(db, minGain, maxGain);
    masterDb.store(db);
    level.store(std::pow(10.f, db / 20.f));
}

void Engine::ringOut() noexcept {
    offlineTail = true;
    gestures.store(0);
    player.disarm();
    player.release();
    listen.stop();
    midiOut.cancel();
    for (auto& group : voices)
        for (auto& voice : group) voice.release();
    for (auto& chord : chords) chord = {};
}

void Engine::prepare(int sampleRate) noexcept {
    stop();
    offlineTail = false;
    rate = std::clamp(sampleRate, 8000, 768000);
    clock.prepare(rate);
    player.prepare(rate);
    listen.reset();
    audition = false;
    preroll = 0;
    rack.prepare(rate);
    sends.prepare(rate);
    for (size_t i = 0; i < voices.size(); ++i) {
        parts[i] = bass[i].voices();
        manualChip[i] = bass[i].chip.read();
        for (auto& v : voices[i]) v.prepare(rate, bass[i].synth.read(), manualChip[i]);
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
    reductionDb.store(0);
}

static void publishPeak(std::atomic<float>& meter, float value) noexcept {
    float held = meter.load();
    if (value > held && !meter.compare_exchange_strong(held, value))
        meter.store(value);
}

bool Engine::follow(midi::Input::State s, int frames) noexcept {
    if (s.serial != serial || s.pulses < pulses) {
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

float Engine::synthSample(size_t t) noexcept {
    if (t < chords.size() && chords[t].engaged) {
        bool any = false;
        for (bool gated : chords[t].gated) any = any || gated;
        if (any) {
            chordSelect(t, false);
            ++chords[t].age;
        }
    }
    float sum = voices[t][0].next();
    for (int r = 1; r < Poly::count; ++r)
        if (parts[t] > 1 || !voices[t][r].silent()) sum += voices[t][r].next();
    const float step = 0.5f / rampLength;
    const float goal = parts[t] > 1 ? 0.5f : 1.f;
    trim[t] += std::clamp(goal - trim[t],-step,step);
    return sum * trim[t];
}

void Engine::render(float* const* outputs, int channels, int frames, int stem, std::uint64_t micros) noexcept {
    if (frames <= 0) return;
    latchAudible();
    for (auto& kit : kits) kit.block();
    listen.block(rate);
    const auto outputEpoch = midiOut.epoch();
    const auto request = command.load();
    const int oldTrack = player.track;
    unsigned heldMask = 0;
    for (int r = 0; r < Poly::count; ++r)
        if (player.holding(r)) heldMask |= 1u << r;
    for (size_t t = 0; t < bass.size(); ++t) {
        const int count = bass[t].voices();
        if (parts[t] == count) continue;
        parts[t] = count;
        if (chords[t].engaged) voices[t][0].release();
        chords[t] = {};
        for (int r = 1; r < Poly::count; ++r) {
            voices[t][r].release();
            active[t][r] = {};
            seq[t].lanes[r] = {};
        }
        if (oldTrack == int(t)) player.release();
    }
    const bool reset = player.block(micros, frames);
    if (oldTrack >= 0 && oldTrack < 2 && (reset || player.held < 0))
        for (int r = 0; r < Poly::count; ++r)
            if (heldMask & (1u << r)) voices[oldTrack][r].release();
    const auto sync = midiIn.read();
    if (generation != (request >> 1)) {
        generation = request >> 1;
        preroll = 0;
        player.counting.store(0);
        serial = pulses = budget = windowPulse = 0;
        silence = windowFrames = 0;
        speed = tempo.load() * 50;
        clockBpm.store(0);
        clock.stop();
    }
    const bool running = !offlineTail && (sync.enabled ? follow(sync, frames) : (request & 1u) != 0);
    if (sync.enabled && !running && player.held >= 0) {
        for (int r = 0; r < Poly::count; ++r)
            if (player.holding(r)) voices[player.track][r].release();
        player.release();
    }
    std::array<Stereo, 4> targets{};
    std::array<float, 4> peaks{};
    std::array<bool, 4> solo{};
    unsigned audible = 0;
    bool soloing = false;
    for (size_t i = 0; i < tracks.size(); ++i) {
        solo[i] = tracks[i].solo.load();
        soloing |= solo[i];
    }
    for (size_t i = 0; i < tracks.size(); ++i) {
        auto& t = tracks[i];
        if (t.muted.load() || (soloing && !solo[i])) continue;
        audible |= 1u << i;
        const float gain = std::pow(10.f, std::clamp(t.gain.load(), -60, 6) / 20.f);
        const float pan = std::clamp(t.pan.load(), -100, 100) / 100.f;
        targets[i] = {gain * std::min(1.f, 1 - pan), gain * std::min(1.f, 1 + pan)};
    }
    const float monitorMix = float(testTone.load());
    const bool pending = std::min(player.due[0], player.due[1]) < frames;
    const bool preview = !offlineTail && !running && !sync.enabled
                         && (pending || player.held >= 0 || player.preview > 0);
    const bool starting = running && clock.frame() == 0;
    const bool firstPreview = preview && !audition;
    audition = preview;
    if (starting || firstPreview) {
        if (starting && player.wantsCount()) preroll = 17;
        player.release();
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
        manualChip[i] = bass[i].chip.read();
        for (int r = 0; r < parts[i]; ++r) updatePatch(i,r);
    }
    const int bpm = sync.enabled ? (speed + 25) / 50 : tempo.load();
    clock.setTempo(bpm);
    clock.setSwing(swing.load());
    const int held = offlineTail ? 0 : gestures.load();
    rack.block(effects, bpm, held & echo, held & space);
    for (size_t i = 0; i < tracks.size(); ++i)
        crunches[i].block(tracks[i].crunch.read());
    if (stem < 0) {
        std::array<int, fx::Sends::tracks> delayLevels{}, reverbLevels{};
        for (size_t i = 0; i < tracks.size(); ++i) {
            delayLevels[i] = tracks[i].delaySend.load();
            reverbLevels[i] = tracks[i].reverbSend.load();
        }
        sends.block(effects, delayLevels, reverbLevels, bpm);
    }
    if (firstPreview || (starting && preroll)) {
        rack.edge(effects, 0, true);
        if (stem < 0) sends.edge(effects, 0, true);
    }
    const bool silent = muted.load();
    midiOut.block(outputEpoch,micros,rate,frames,silent || monitorMix ? 0u : audible,
                  running && !sync.enabled && stem < 0,parts);
    const float next = (running || preview || offlineTail) && !silent ? level.load() : 0.f;
    if (next != target) {
        target = next;
        remaining = rampLength;
        delta = (target - amplitude) / rampLength;
    }

    const float previewGain = muted.load() || monitorMix ? 0.f : level.load();
    float peakValue = 0;
    for (int i = 0; i < frames; ++i) {
        int units = -1;
        if (sync.enabled && running) {
            // Recover late pulses gradually. Never advance past confirmed musical time.
            const int catchup = budget > std::uint64_t(125 * rate) ? speed / 2 : 0;
            units = int(std::min<std::uint64_t>(budget, speed + catchup));
            budget -= units;
        }
        const bool tick = running && clock.tick(units);
        if (tick && preroll) {
            --preroll;
            player.counting.store((preroll + 3) / 4);
        }
        if (!offlineTail && midiOut.enabled()) midiOut.frame(i,bpm,preroll > 0);
        if (tick) {
            if (clock.step() % 4 == 0) player.beat(clock.step() / 4, preroll > 0);
            if (!preroll) advanceTracks(stem);
            if (edge) player.sustain(Groove::Time(edge - 1) * Clock::ticks + clock.offset(), false);
        }
        const auto now = running && edge ? Groove::Time(edge - 1) * Clock::ticks + clock.offset() : 0;
        if (running && !preroll) {
            std::array<unsigned, 4> fired{};
            for (size_t j = 0; j < tracks.size(); ++j)
                if (now >= seq[j].next) fired[j] = dispatch(j, now);
            if (held && clock.slice() >= 0 && clock.slice() % 3 == 0) {
                std::array<Step, drums::rows> hits{};
                hits[drums::snare] = {36, 76, 60, true, clock.slice() == 0};
                if ((held & roll) && !(fired[2] & (1u << drums::snare))) {
                    kits[0].playHits(hits, 1u << drums::snare);
                    midiOut.drum(2,drums::snare,76);
                }
                if ((held & fill) && clock.slice() % 6 == 0) {
                    const int tom = drums::highTom - (clock.step() / 2) % 3;
                    hits[tom] = {36, 90, 60, true};
                    if (!(fired[3] & (1u << tom))) {
                        kits[1].playHits(hits, 1u << tom);
                        midiOut.drum(3,tom,90);
                    }
                }
            }
        }
        while (std::min(player.due[0], player.due[1]) <= i) {
            const int q = player.due[1] < player.due[0];
            if (running || preview) playNote(player.next[q], now, running && !preroll);
            player.pop(q);
        }
        if (running && !preroll && (i == frames - 1 || clock.slice() == 6))
            player.sustain(now, false);
        if (player.preview > 0) --player.preview;
        if (remaining > 0)
            amplitude = --remaining == 0 ? target : amplitude + delta;
        Stereo value{};
        if (running || preview || offlineTail || amplitude > 0) {
            const float stepSize = 1.f / rampLength;
            blend += std::clamp(monitorMix - blend, -stepSize, stepSize);
            Stereo mix{};
            std::array<fx::Stereo, fx::Sends::tracks> post{};
            for (size_t j = 0; j < gains.size(); ++j) {
                const float raw = j < 2 ? synthSample(j) : kits[j - 2].next() * 0.85f;
                const float source = crunches[j].process(raw);
                for (int side = 0; side < 2; ++side) {
                    auto& gain = gains[j][side];
                    gain += std::clamp(targets[j][side] - gain, -stepSize, stepSize);
                    const float sample = source * gain;
                    peaks[j] = std::max(peaks[j], std::abs(sample));
                    mix[side] += sample;
                    if (stem == int(j)) value[side] = sample;
                    if (stem < 0) post[j][side] = sample;
                }
            }
            if (stem < 0) {
                fx::Stereo sendMix{};
                if (sends.process(post, sendMix)) {
                    mix[0] += sendMix[0];
                    mix[1] += sendMix[1];
                }
                mix = rack.process(mix);
            }
            const float click = running ? player.click() : 0;
            if (click != 0) for (auto& side : mix) side += click;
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
        if (stem < 0) {
            const float sample = listen.next(previewGain);
            for (float& side : value) side += sample;
        }
        lastSample = value;
        peakValue = std::max({peakValue, std::abs(value[0]), std::abs(value[1])});
        for (int ch = 0; ch < channels; ++ch)
            if (outputs[ch] != nullptr)
                outputs[ch][i] = channels == 1 ? (value[0] + value[1]) * 0.5f : value[ch % 2];
    }
    if (!running && !offlineTail)
        for (auto& track : tracks)
            track.position.store(0);
    reductionDb.store(running && stem < 0 ? rack.reduction() : 0.f);
    currentStep.store(clock.step());
    // Only the UI can change this between load and CAS, and only to zero.
    publishPeak(heldPeak, peakValue);
    for (size_t j = 0; j < tracks.size(); ++j)
        publishPeak(tracks[j].peak, peaks[j]);
}
}
