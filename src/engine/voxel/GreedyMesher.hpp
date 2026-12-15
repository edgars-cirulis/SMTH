#pragma once

#include "BlockRegistry.hpp"
#include "VoxelWorld.hpp"

namespace Engine::Voxel {

class GreedyMesher {
   public:
    // Builds only visible faces for one chunk. Neighbour chunks are queried
    // through VoxelWorld, so shared borders are not emitted twice.
    static VoxelMeshData build(const VoxelWorld& world, Int3 chunkCoord, const BlockRegistry& blocks);
    static VoxelMeshData build(const VoxelChunkSnapshot& snapshot, const BlockRegistry& blocks);
};

}  // namespace Engine::Voxel
