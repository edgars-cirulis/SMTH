#pragma once

#include "VoxelWorld.hpp"

#include <array>

namespace Engine::Voxel {

// Vertex ambient-occlusion values (out of 255) for 0..3 occluding neighbours.
// A corner is never fully black, and direct sunlight is not affected.
inline constexpr std::array<std::uint8_t, 4> kAoLevels{ 255, 244, 228, 214 };

class GreedyMesher {
   public:
    // Builds the visible faces of the blocks in one chunk. Each face belongs to
    // the chunk that owns its block, so a chunk border is never emitted twice.
    static VoxelMeshData build(const VoxelWorld& world, Int3 chunkCoord);
    static VoxelMeshData build(const VoxelChunkSnapshot& snapshot);
};

}  // namespace Engine::Voxel
