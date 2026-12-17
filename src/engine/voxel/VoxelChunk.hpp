#pragma once

#include "VoxelTypes.hpp"

#include <array>

namespace Engine::Voxel {

// A 16^3 block section. Coordinates passed to get/set are chunk-local.
class VoxelChunk {
   public:
    BlockId get(int x, int y, int z) const noexcept { return inside(x, y, z) ? blocks[index(x, y, z)] : Air; }

    // Returns true if the block changed.
    bool set(int x, int y, int z, BlockId id) noexcept
    {
        if (!inside(x, y, z))
            return false;
        BlockId& target = blocks[index(x, y, z)];
        if (target == id)
            return false;
        nonAir += (id != Air) - (target != Air);
        target = id;
        markMeshDirty();
        return true;
    }

    bool dirtyMesh() const noexcept { return dirty; }
    void clearDirty() noexcept { dirty = false; }
    void markMeshDirty() noexcept
    {
        dirty = true;
        ++revision;
    }
    std::uint64_t meshRevision() const noexcept { return revision; }

    const std::array<BlockId, ChunkBlockCount>& data() const noexcept { return blocks; }
    std::size_t nonAirCount() const noexcept { return static_cast<std::size_t>(nonAir); }

   private:
    static constexpr bool inside(int x, int y, int z) noexcept
    {
        return x >= 0 && x < ChunkSize && y >= 0 && y < ChunkSize && z >= 0 && z < ChunkSize;
    }
    static constexpr std::size_t index(int x, int y, int z) noexcept
    {
        return static_cast<std::size_t>(x + ChunkSize * (z + ChunkSize * y));
    }

    std::array<BlockId, ChunkBlockCount> blocks{};
    std::uint64_t revision = 1;
    int nonAir = 0;
    bool dirty = true;
};

}  // namespace Engine::Voxel
