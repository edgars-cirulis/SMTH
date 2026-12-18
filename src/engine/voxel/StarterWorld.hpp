#pragma once

#include "WorldGenerator.hpp"

namespace Engine::Voxel {

// Where the player starts and where the crypt stands. Both depend on the terrain of the seed:
// the player starts on dry, level ground, the crypt on the flattest ground close by.
struct StarterPlan {
    OverworldConfig config;  // The base settings, with clearings for the crypt and the spawn.
    int spawnX = 0;
    int spawnZ = 0;
    int cryptX = 0;  // The corner of the crypt with the lowest x and z.
    int cryptZ = 0;
};

StarterPlan planStarterWorld(const OverworldConfig& base = {});

struct StarterWorldStats {
    WorldGenerationStats overworld{};
    OverworldConfig config;  // What the rest of the world must be generated with.
    std::size_t cryptBlocksPlaced = 0;
    std::size_t chunks = 0;
    std::size_t blocks = 0;
    int cryptX = 0;
    int cryptZ = 0;
    int cryptFloorY = 0;
    int spawnX = 0;
    int spawnZ = 0;
    int spawnGroundY = WorldMinY;
};

// The starting area: 5x5 generated columns around the spawn, a handcrafted crypt on a levelled
// platform and a flat, clear spawn pad.
StarterWorldStats buildStarterWorld(VoxelWorld& world, const StarterPlan& plan);
StarterWorldStats buildStarterWorld(VoxelWorld& world, const OverworldConfig& config = {});

}  // namespace Engine::Voxel
