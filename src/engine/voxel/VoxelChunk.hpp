#pragma once

#include "VoxelTypes.hpp"

#include <array>
#include <cstdint>

namespace Engine::Voxel {

class VoxelChunk {
   public:
    static constexpr int Size = ChunkSize;

    BlockId get(int x, int y, int z) const noexcept
    {
        if (!inside(x, y, z))
            return Air;
        return blocks[index(x, y, z)];
    }

    bool set(int x, int y, int z, BlockId id) noexcept
    {
        if (!inside(x, y, z))
            return false;
        BlockId& target = blocks[index(x, y, z)];
        if (target == id)
            return false;
        target = id;
        ++revision;
        dirty = true;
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
    std::size_t nonAirCount() const noexcept
    {
        std::size_t count = 0;
        for (BlockId id : blocks)
            count += id != Air;
        return count;
    }

    static constexpr bool inside(int x, int y, int z) noexcept { return x >= 0 && x < Size && y >= 0 && y < Size && z >= 0 && z < Size; }

    static constexpr std::size_t index(int x, int y, int z) noexcept { return static_cast<std::size_t>(x + Size * (z + Size * y)); }

   private:
    std::array<BlockId, ChunkBlockCount> blocks{};
    std::uint64_t revision = 1;
    bool dirty = true;
};

}  // namespace Engine::Voxel
