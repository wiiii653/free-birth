#pragma once
#include "audio/Engine.h"
#include "project/Project.h"
#include "sequencer/PatternEditor.h"
#include <algorithm>

namespace fb {
// Paste or double one track slot's whole bank as one published version,
// including the slot length. UI and tests share this path.
inline bool pasteBank(Engine& engine, int track, const Bank& clip, bool duplicate) {
    if (track < 0 || track >= 4) return false;
    auto& t = engine.tracks[track];
    const int n = t.steps();
    if (n < 1 || (duplicate && n > Pattern::capacity / 2)) return false;
    const int rows = track < 2 ? engine.bass[track].voices() : engine.kits[track - 2].size();
    if (rows < 1 || (track < 2 && rows > Poly::count)) return false;
    if (!duplicate && clip.lanes.size() != size_t(rows)) return false;
    const int slot = t.selected();
    t.beginEdit(slot);
    if (track < 2) {
        PatternEditor editor(engine.bass[track]);
        auto parts = editor.parts();
        for (int r = 0; r < rows; ++r) {
            if (duplicate) {
                for (int j = 0; j < n; ++j) parts[r][j + n] = parts[r][j];
            } else {
                parts[r] = clip.lanes[r];
            }
        }
        editor.pasteParts(parts);
    } else {
        for (int k = 0; k < rows; ++k) {
            PatternEditor editor(engine.kits[track - 2].lanes[k].pattern);
            if (duplicate) {
                auto steps = editor.copy();
                std::copy_n(steps.begin(), n, steps.begin() + n);
                editor.paste(steps);
            } else {
                editor.paste(clip.lanes[k]);
            }
        }
    }
    t.setLength(duplicate ? 2 * n : clip.length);
    t.endEdit(slot);
    return true;
}
}
