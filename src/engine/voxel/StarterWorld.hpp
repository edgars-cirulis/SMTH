#pragma once

#include "WorldGenerator.hpp"

namespace Engine::Voxel {

struct StarterWorldStats {
    WorldGenerationStats overworld{};
    std::size_t cryptBlocksPlaced = 0;
    std::size_t chunks = 0;
    std::size_t blocks = 0;
    int cryptFloorY = 0;
    int spawnX = 0;
    int spawnZ = 40;
    int spawnGroundY = WorldMinY;
};

inline constexpr Int3 kCryptOrigin{ 24, 0, 24 };  // Height follows the terrain.

// The starting area: 5x5 generated columns, a handcrafted crypt on a raised
// platform and a flat, clear spawn pad.
StarterWorldStats buildStarterWorld(VoxelWorld& world, const OverworldConfig& config = {});

}  // namespace Engine::Voxel
