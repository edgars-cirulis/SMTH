#pragma once

#include <cstdint>

namespace Game {
class Dice {
   public:
    explicit Dice(std::uint64_t seed = 0x9e3779b97f4a7c15ull) noexcept : state(seed * 0x9e3779b97f4a7c15ull ^ 0xd1b54a32d192ed03ull) {}

    std::uint32_t next() noexcept
    {
        state += 0x9e3779b97f4a7c15ull;
        std::uint64_t z = state;
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
        return static_cast<std::uint32_t>((z ^ (z >> 31)) >> 32);
    }
    float unit() noexcept { return static_cast<float>(next() >> 8) / 16777216.0f; }
    float range(float low, float high) noexcept { return low + (high - low) * unit(); }
    int between(int low, int high) noexcept { return low + static_cast<int>(next() % static_cast<std::uint32_t>(high - low + 1)); }
    bool chance(float share) noexcept { return unit() < share; }

   private:
    std::uint64_t state;
};
}
