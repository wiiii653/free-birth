#pragma once
#include "project/Project.h"

namespace fb {
struct Wave {
    int rate = 48000, bits = 24, bars = 4;
    bool stems(const Project&, const std::filesystem::path&, const std::atomic<bool>* cancel = nullptr,
               std::atomic<int>* progress = nullptr) const;
    bool render(const Project&, const std::filesystem::path&, const std::atomic<bool>* cancel = nullptr,
                std::atomic<int>* progress = nullptr) const;
private:
    bool write(const Project&, const std::filesystem::path&, const std::atomic<bool>*,
               std::atomic<int>*, int stem) const;
};
}
