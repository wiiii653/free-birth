#pragma once
#include "Poly.h"
#include "Roll.h"
#include <iterator>

namespace fb {
struct Harmony {
    struct Shape { const char* name; int a, b, c; };
    static constexpr Shape shapes[]{
        {"Major",4,7,0}, {"Minor",3,7,0}, {"Sus 2",2,7,0}, {"Sus 4",5,7,0},
        {"Diminished",3,6,0}, {"Augmented",4,8,0}, {"Major 7",4,7,11},
        {"Minor 7",3,7,10}, {"Dominant 7",4,7,10}, {"Minor 9 (no 5)",3,10,14},
        {"Power",7,12,0}, {"Octave",12,0,0}
    };
    enum Result { ok, empty, outside, occupied };

    // Put the inversion bass and higher chord tones below the unchanged root.
    static Result build(Poly::Parts& parts, const Roll& phrase, int root, int shape, int inversion) {
        if (root < 0 || root >= Poly::count || shape < 0 || shape >= int(std::size(shapes))
            || phrase.first() < 0) return empty;
        const auto& chord = shapes[shape];
        int offsets[]{chord.a,chord.b,chord.c};
        const int notes = chord.c ? 3 : chord.b ? 2 : 1;
        if (inversion < 0 || inversion > notes || (inversion && chord.b >= 12) ||
            (inversion && chord.a >= 12) || (inversion && chord.c >= 12)) return outside;
        if (inversion)
            for (int j = inversion-1; j < notes; ++j) offsets[j] -= 12;
        auto draft = parts;
        for (int j = 0; j < notes; ++j) {
            auto& target = draft[(root+j+1)%Poly::count];
            for (int i = 0; phrase.valid(i); ++i) {
                if (!phrase.selected[i] || !phrase.on(i)) continue;
                if (target[i].enabled) return occupied;
                Step s = phrase.steps[i];
                s.note += offsets[j];
                if (s.note < Pattern::minNote || s.note > Pattern::maxNote) return outside;
                target[i] = s;
            }
        }
        parts = draft;
        return ok;
    }
};
}
