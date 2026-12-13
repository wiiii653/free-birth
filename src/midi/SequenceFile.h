#pragma once
#include "project/Project.h"

namespace fb::midi {
// A file import is always scoped to one bank. Channel zero merges channels.
struct Part {
    Bank bank;
    int hits = 0, collisions = 0;
};
Part importPart(const std::filesystem::path&, int track, int channel, int firstBar, int length,
                int resolution, int swing, int quantize, bool polyphonic = false);
void exportSequence(const std::filesystem::path&, const Project&, int bars);
}
