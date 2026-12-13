#pragma once
#include "Song.h"

namespace fb {
// Message thread only. Keep the whole scene, including fractional recorded lengths.
struct Arrangement {
    Song song;
    int index;
    bool valid() const { return index >= 0 && index < song.length && song.length <= Song::capacity; }
    bool duplicate() {
        if (!valid() || song.length >= Song::capacity) return false;
        for (int i = song.length; i > index; --i) song.scenes[i] = song.scenes[i - 1];
        ++song.length;
        ++index;
        return true;
    }
    bool remove() {
        if (!valid() || song.length <= 1) return false;
        const auto old = song.scenes[index];
        --song.length;
        for (int i = index; i < song.length; ++i) song.scenes[i] = song.scenes[i + 1];
        song.scenes[song.length] = old;
        index = std::min(song.length - 1, index);
        return true;
    }
    bool moveTo(int to) {
        if (!valid() || to < 0 || to >= song.length || index == to) return false;
        const int direction = to > index ? 1 : -1;
        while (index != to) {
            std::swap(song.scenes[index], song.scenes[index + direction]);
            index += direction;
        }
        return true;
    }
    bool duration(int steps) {
        if (!valid() || steps < 1 || steps > 128) return false;
        auto& scene = song.scenes[index];
        scene.duration = steps % 16 ? steps : 0;
        scene.bars = (steps + 15) / 16;
        return true;
    }
};
}
