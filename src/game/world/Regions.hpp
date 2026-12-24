#pragma once

#include "engine/voxel/Biomes.hpp"

#include <cstdint>
#include <string>

namespace Game {
struct Region {
    std::uint32_t id = 0;
    std::string name;
    std::string kind;
};

Region regionAt(std::uint32_t seed, Engine::Voxel::Biome biome, int x, int z);
std::string waystoneName(std::uint32_t seed, int x, int z);
}
