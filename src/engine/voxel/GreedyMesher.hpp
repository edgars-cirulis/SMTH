#pragma once

#include "VoxelWorld.hpp"

#include <array>

namespace Engine::Voxel {
class GreedyMesher {
   public:
    static VoxelMeshData build(const VoxelWorld& world, Int3 chunkCoord);
    static VoxelMeshData build(const VoxelChunkSnapshot& snapshot);
};
}
