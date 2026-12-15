#pragma once

#include "BlockRegistry.hpp"
#include "VoxelWorld.hpp"

#include <cstdint>

namespace Engine::Voxel {

struct OverworldConfig {
    std::uint32_t seed = 0xC05F05u;
    int minChunkX = -2;
    int maxChunkX = 2;
    int minChunkZ = -2;
    int maxChunkZ = 2;
    int baseHeight = 8;
    int heightVariation = 8;
    bool generateTrees = true;
};

struct WorldGenerationStats {
    std::size_t chunksCreated = 0;
    std::size_t blocksWritten = 0;
    std::size_t treesCreated = 0;
};

class WorldGenerator {
   public:
    static WorldGenerationStats generateOverworld(VoxelWorld& world, const BlockRegistry& blocks, const OverworldConfig& config = {});
    // Deterministically generates one X/Z column of chunks (Y=0 and Y=1).
    // Feature candidates are chunk-local and world-anchored so generation
    // order does not change the result at chunk seams.
    static WorldGenerationStats generateChunk(VoxelWorld& world,
                                              const BlockRegistry& blocks,
                                              const OverworldConfig& config,
                                              Int3 chunkCoord);
};

}  // namespace Engine::Voxel
