#pragma once

#include "VoxelWorld.hpp"

#include <array>

namespace Engine::Voxel {
inline constexpr std::array<std::uint8_t, 4> kAoLevels{ 255, 244, 228, 214 };

class GreedyMesher {
   public:
    static VoxelMeshData build(const VoxelWorld& world, Int3 chunkCoord);
    static VoxelMeshData build(const VoxelChunkSnapshot& snapshot);
};
}
