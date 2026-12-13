#pragma once
#include "project/Project.h"

namespace fb {
struct Wave {
    int rate = 48000, bits = 24, bars = 4;
    bool render(const Project&, const std::filesystem::path&, const std::atomic<bool>* cancel = nullptr,
                std::atomic<int>* progress = nullptr) const;
};
}
