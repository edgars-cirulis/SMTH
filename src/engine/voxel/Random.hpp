#pragma once

#include <cstdint>

namespace Engine::Voxel {
class Random {
   public:
    explicit Random(std::uint32_t seed) : state(seed ? seed : 0x9e3779b9u) {}
    std::uint32_t next() noexcept
    {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return state;
    }
    float unit() noexcept { return static_cast<float>(next() >> 8) * (1.0f / 16777216.0f); }
    int range(int low, int high) noexcept { return low + static_cast<int>(next() % static_cast<std::uint32_t>(high - low + 1)); }
    bool chance(float probability) noexcept { return unit() < probability; }

   private:
    std::uint32_t state;
};
}
