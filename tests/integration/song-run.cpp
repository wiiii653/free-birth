// Run without a device. Check 30 minutes of frame time for both clock sources.
#include "audio/Engine.h"
#include <memory>
#include <iostream>
#include <cmath>

using namespace fb;
int main() {
    constexpr int rate = 48000, buffer = 128, frames = 1800 * rate, tempo = 137;
    for (bool external : {false, true}) {
        auto eStorage = std::make_unique<Engine>();
        Engine& e = *eStorage;
        e.prepare(rate);
        e.setTempo(tempo);
        e.swing.store(64);
        e.effects.values[fx::delay].store(70);
        e.effects.values[fx::reverb].store(50);
        e.tracks[0].setLength(15);
        Song song;
        song.enabled = true;
        song.length = 3;
        song.scenes[0].bars = 2;
        song.scenes[1].clips = {1, 0, 0, Scene::rest};
        song.scenes[2].clips = {0, Scene::rest, 0, 0};
        e.timeline.apply(song);
        if (external) {
            e.midiIn.arm(true);
            e.midiIn.receive(0xfa);
        } else e.play();
        float left[buffer], right[buffer];
        float* outputs[]{left, right};
        int previous = 0, transitions = 0, pulses = 0;
        float peak = 0;
        for (int start = 0; start < frames; start += buffer) {
            if (external) {
                while (std::int64_t(pulses) * 60 * rate <= std::int64_t(start) * tempo * 24) {
                    e.midiIn.receive(0xf8);
                    ++pulses;
                }
            }
            e.render(outputs, 2, buffer);
            for (auto channel : outputs)
                for (int i = 0; i < buffer; ++i) {
                    if (!std::isfinite(channel[i]) || std::abs(channel[i]) > 1) return 1;
                    peak = std::max(peak, std::abs(channel[i]));
                }
            if (e.step() != previous) {
                if (e.step() != (previous + 1) % 16) return 2;
                ++transitions;
                previous = e.step();
            }
            const auto bar = transitions / 16 % 4;
            if (e.timeline.position.load() != std::max(0, bar - 1)) return 3;
            if (bar == 3 && e.tracks[1].position.load() != -1) return 4;
            const auto expected = std::int64_t(start + buffer - 1) * tempo / (rate * 15);
            // Swing and the interpolation delay may defer one sixteenth.
            if (transitions > expected || transitions < expected - 1) return 5;
        }
        std::cout << (external ? "MIDI" : "Internal") << " frames " << frames
                  << ", steps " << transitions + 1 << ", peak " << peak << '\n';
        if (peak == 0 || transitions + 1 != 30 * tempo * 4) return 6;
    }
}
