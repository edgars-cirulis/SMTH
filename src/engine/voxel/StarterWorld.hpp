#pragma once

#include "WorldGenerator.hpp"

namespace Engine::Voxel {
struct StarterPlan {
    OverworldConfig config;
    int spawnX = 0;
    int spawnZ = 0;
    int cryptX = 0;
    int cryptZ = 0;
};

StarterPlan planStarterWorld(const OverworldConfig& base = {});

struct StarterWorldStats {
    WorldGenerationStats overworld{};
    OverworldConfig config;
    std::size_t cryptBlocksPlaced = 0;
    std::size_t chunks = 0;
    std::size_t blocks = 0;
    int cryptX = 0;
    int cryptZ = 0;
    int cryptFloorY = 0;
    int cryptWidth = 0;
    int cryptDepth = 0;
    Int3 throne{};
    int spawnX = 0;
    int spawnZ = 0;
    int spawnGroundY = WorldMinY;
};

StarterWorldStats buildStarterWorld(VoxelWorld& world, const StarterPlan& plan);
StarterWorldStats buildStarterWorld(VoxelWorld& world, const OverworldConfig& config = {});
}
