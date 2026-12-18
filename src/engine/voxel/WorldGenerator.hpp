#pragma once

#include "VoxelWorld.hpp"

#include <cstdint>

namespace Engine::Voxel {

inline constexpr std::uint32_t kDefaultWorldSeed = 0xC05F05u;

struct OverworldConfig {
    std::uint32_t seed = kDefaultWorldSeed;
    int baseHeight = 73;
    int heightVariation = 56;
    // Terrain below this level is flooded. Blocks at the level are the beach.
    int seaLevel = 60;
    // Lakes are not dug within this distance of (dryCenterX, dryCenterZ), so
    // the starter area stays on dry land.
    int dryCenterX = 8;
    int dryCenterZ = 34;
    int dryRadius = 40;
    bool generateTrees = true;
};

struct WorldGenerationStats {
    std::size_t chunksCreated = 0;
    std::size_t blocksWritten = 0;
    std::size_t treesCreated = 0;

    WorldGenerationStats& operator+=(const WorldGenerationStats& other)
    {
        chunksCreated += other.chunksCreated;
        blocksWritten += other.blocksWritten;
        treesCreated += other.treesCreated;
        return *this;
    }
};

// Generates one 16x16 column of terrain and vegetation. The result depends only
// on the config and the column, and trees never cross into a neighbouring
// column, so columns can be generated in any order.
WorldGenerationStats generateColumn(VoxelWorld& world, const OverworldConfig& config, int chunkX, int chunkZ);

}  // namespace Engine::Voxel
