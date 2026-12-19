#pragma once
#include "instruments/acid/Acid.h"
#include "instruments/drums/Drums.h"
#include <atomic>
#include "effects/Crunch.h"
#include "effects/Rack.h"
#include "effects/Sends.h"
#include "sequencer/Live.h"
#include "midi/Input.h"
#include "midi/Output.h"

namespace fb {
static_assert(std::atomic<unsigned>::is_always_lock_free);
static_assert(std::atomic<int>::is_always_lock_free);
static_assert(std::atomic<float>::is_always_lock_free);

// One immutable version of every lane and length for a track slot. The audio
// thread reads the reader-owned copy for its whole block. The writer fills its
// own copy, then exchanges it with the one-buffer mailbox; a mailbox bit marks
// a fresh version that the reader swaps in at the next block boundary.
template<int Lanes>
struct AudibleSlot {
    std::array<std::array<Pattern::Word, Pattern::capacity>, Lanes> word{};
    std::array<std::array<Pattern::LockWord, Pattern::capacity>, Lanes> lock{};
    int length = Clock::steps;
};

template<int Lanes>
struct AudibleTrack {
    std::array<std::array<AudibleSlot<Lanes>, 3>, Pattern::slots> buffers{};
    std::array<std::atomic<unsigned>, Pattern::slots> mailbox{};
    std::array<unsigned char, Pattern::slots> reader{};
    std::array<unsigned char, Pattern::slots> writer{};
};

class Engine {
public:
    static constexpr int defaultGain = -30, minGain = -60, maxGain = -12;
    static constexpr int defaultTempo = 120;
    Engine();
    void play() noexcept { command.fetch_or(1u); }
    void stop() noexcept;
    bool playing() const noexcept {
        const auto sync = midiIn.read();
        return sync.enabled ? sync.playing && sync.pulses != 0 : (command.load() & 1u) != 0;
    }
    Timeline timeline;
    Take take;
    bool record() noexcept {
        if (midiIn.external() || timeline.read().enabled) return false;
        auto state = command.load();
        take.arm();
        if (command.compare_exchange_strong(state, state | 1u)) return true;
        take.end();
        return false;
    }
    enum Gesture { fill = 1, roll = 2, echo = 4, space = 8 };
    std::atomic<int> gestures{0};
    std::atomic<int> cycle{0};
    midi::Input midiIn;
    midi::Output midiOut;
    midi::Player player;
    drums::Preview listen;
    bool recordNotes(bool count) noexcept {
        if (midiIn.external() || timeline.read().enabled) return false;
        auto state = command.load();
        player.arm(count && !(state & 1u));
        if (command.compare_exchange_strong(state, state | 1u)) return true;
        player.disarm();
        return false;
    }
    midi::Mapping mapping; // message thread only
    std::atomic<int> clockBpm{0};
    void setTempo(int bpm) noexcept;
    void setGain(int db) noexcept;
    int bpm() const noexcept { return tempo.load(); }
    int gainDb() const noexcept { return masterDb.load(); }
    bool isMuted() const noexcept { return muted.load(); }
    void selectSlot(int track, int slot, int quantum = 1) noexcept;
    void mute(bool value) noexcept { muted.store(value); }
    struct Bass : Poly {
        acid::Controls synth;
        chip::Controls chip;
    };
    struct Track {
        static constexpr int slotBits = 4, slotMask = (1 << slotBits) - 1;
        Track() { for (auto& n : lengths) n.store(Clock::steps); }
        void beginEdit(int index) noexcept { publication.begin(index); }
        void endEdit(int index) noexcept { publication.end(index); }
        void setLength(int n) noexcept {
            const int index = selected();
            publication.begin(index);
            lengths[index].store(std::clamp(n, 1, Pattern::capacity));
            publication.end(index);
        }
        std::array<std::atomic<int>, Pattern::slots> lengths{};
        Pattern::Publisher publication;
        std::atomic<int> gain{0}, pan{0}, solo{0}, delaySend{0}, reverbSend{0};
        fx::Crunch::Controls crunch;
        std::atomic<float> peak{0};
        int selected() const noexcept { return slot.load() & slotMask; }
        int steps() const noexcept { return lengths[selected()].load(); }
        std::atomic<int> resolution{0};
        std::atomic<int> muted{0}, position{0}, sounding{0};
    private:
        friend class Engine;
        std::atomic<int> slot{1 << slotBits};
    };
    std::atomic<int> swing{50}, seed{338};
    fx::Controls effects;
    std::atomic<float> reductionDb{0};
    std::array<Bass, 2> bass;
    std::array<drums::Machine, 2> kits{drums::Machine(drums::Kit::round),
                                        drums::Machine(drums::Kit::punch)};
    std::array<Track, 4> tracks;
    void monitor(bool value) noexcept { testTone.store(value); }
    int step() const noexcept { return currentStep.load(); }
    float takePeak() noexcept { return heldPeak.exchange(0); }
    // The complete slot version the audio thread holds for the current block.
    // Audio thread or tests after render() returns, not the message thread while playing.
    int audibleLength(int track, int slot) const noexcept;
    Step audibleStep(int track, int slot, int row, int step) const noexcept;
    // Test observation of the raw step column and length dispatch actually
    // schedules. Set only while the caller has exclusive access to the engine.
    using PlaybackObserver = void (*)(void*, int, int, int, int,
                                      const Pattern::Packed*, int) noexcept;
    void observePlayback(PlaybackObserver observer, void* context = nullptr) noexcept {
        playbackObserver = observer;
        playbackContext = context;
    }

    // Only while the device is suspended.
    void prepare(int sampleRate) noexcept;
    // Offline render calls only, between blocks: freeze the clock and step dispatch,
    // release held synth notes and keep voices, rack and master gain running.
    void ringOut() noexcept;
    void render(float* const* outputs, int channels, int frames, int stem = -1, std::uint64_t micros = 0) noexcept;

private:
    std::atomic<unsigned> command{0};
    std::atomic<int> masterDb{defaultGain}, tempo{defaultTempo}, muted{0}, currentStep{0};
    std::atomic<float> level{0}, heldPeak{0};
    unsigned generation = 0;
    Clock clock;
    int preroll = 0;
    bool audition = false;
    void playNote(midi::Player::Event, Groove::Time now, bool capture) noexcept;
    std::uint64_t serial = 0, pulses = 0, windowPulse = 0, budget = 0;
    int silence = 0, windowFrames = 0, speed = 6000;
    bool follow(midi::Input::State, int frames) noexcept;
    std::array<std::array<acid::Voice, Poly::count>, 2> voices;
    std::array<int,2> parts{1,1};
    std::array<float,2> trim{1.f,1.f};
    float synthSample(size_t track) noexcept;
    std::array<std::array<Step, Poly::count>, 2> active{};
    struct Chord {
        bool engaged = false;
        std::array<bool, Poly::count> gated{};
        std::array<Step, Poly::count> notes{};
        std::int64_t age = 0;
        int lastRow = -1;  // sounding row, -1 when nothing is gated
        int patchRow = 0;  // row whose step locks the shared voice uses, kept for the release tail
    };
    std::array<Chord, 2> chords{};
    std::array<chip::Settings, 2> manualChip{};
    bool chordMode(size_t track) const noexcept;
    bool chordRoute(size_t track) noexcept;
    void releaseRow(size_t index, int row) noexcept;
    void chordAdd(size_t track, int row, const Step& step) noexcept;
    void chordRemove(size_t track, int row) noexcept;
    void chordSelect(size_t track, bool force, bool retrigger = false) noexcept;
    acid::Patch patched(size_t index, int row) const noexcept;
    struct Sequence {
        std::array<Groove::Lane, drums::rows> lanes{};
        Groove::Time next = 0, nominal = 0, preview = 0;
        int span = Clock::ticks, pending = 0;
        std::uint64_t ordinal = 0;
    };
    std::array<Sequence, 4> seq{};
    std::array<AudibleTrack<Poly::count>, 2> audibleBass{};
    std::array<AudibleTrack<static_cast<int>(drums::rows)>, 2> audibleKits{};
    PlaybackObserver playbackObserver = nullptr;
    void* playbackContext = nullptr;
    static void publishNotify(void*, int, int) noexcept;
    void initializeAudible() noexcept;
    void publishSlot(int track, int slot) noexcept;
    void latchAudible() noexcept;
    template<int Lanes>
    static const AudibleSlot<Lanes>& currentSlot(const AudibleTrack<Lanes>& bank, int slot) noexcept {
        return bank.buffers[slot][bank.reader[slot]];
    }
    const AudibleSlot<Poly::count>& bassSlot(int track, int slot) const noexcept {
        return currentSlot(audibleBass[track], slot);
    }
    const AudibleSlot<static_cast<int>(drums::rows)>& kitSlot(int kit, int slot) const noexcept {
        return currentSlot(audibleKits[kit], slot);
    }
    unsigned dispatch(size_t track, Groove::Time now) noexcept;
    std::array<acid::Patch, 2> manual{};
    fx::Rack rack;
    fx::Sends sends;
    std::array<fx::Crunch, 4> crunches{};
    std::uint64_t edge = 0, origin = 0;
    void updatePatch(size_t index, int row) noexcept;
    std::array<int, 4> cursor{}, playingSlot{};
    using Stereo = std::array<float, 2>;
    std::array<Stereo, 4> gains{};
    void resetTracks() noexcept;
    void advanceTracks(int stem) noexcept;
    std::atomic<int> testTone{0};
    int rate = 48000;
    float blend = 0;
    Stereo lastSample{}, restartTail{};
    int tailFrames = 0;
    double phase = 0, increment = 0;
    int rampLength = 1, remaining = 0;
    bool offlineTail = false;
    float amplitude = 0, target = 0, delta = 0;
};
}
