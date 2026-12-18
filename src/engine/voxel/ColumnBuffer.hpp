#pragma once

#include "VoxelTypes.hpp"

#include <vector>

namespace Engine::Voxel {

inline constexpr int kColumnBlocksHigh = 320;  // From WorldMinY up to y = 255.
inline constexpr int kColumnTopY = WorldMinY + kColumnBlocksHigh - 1;

// The blocks of one 16 x 16 column, all the way up, while it is being generated. Writes
// outside the column are ignored, which is how a tree that reaches over the border is
// cut off by it: the neighbour makes the other part.
//
// The layout is the same as a section's, one layer after the other, so a section is
// a slice of it.
class ColumnBuffer {
   public:
    ColumnBuffer(int firstX, int firstZ)
        : originX(firstX), originZ(firstZ), blocks(static_cast<std::size_t>(kColumnBlocksHigh) * ChunkSize * ChunkSize, Air)
    {}

    int firstX() const noexcept { return originX; }
    int firstZ() const noexcept { return originZ; }

    bool contains(int x, int y, int z) const noexcept
    {
        return x >= originX && x < originX + ChunkSize && z >= originZ && z < originZ + ChunkSize && y >= WorldMinY && y <= kColumnTopY;
    }

    BlockId get(int x, int y, int z) const noexcept { return contains(x, y, z) ? blocks[index(x, y, z)] : Air; }

    void set(int x, int y, int z, BlockId id) noexcept
    {
        if (contains(x, y, z))
            blocks[index(x, y, z)] = id;
    }

    // Section `sectionY` as ChunkBlockCount blocks.
    const BlockId* section(int sectionY) const noexcept
    {
        return blocks.data() + static_cast<std::size_t>(sectionY * ChunkSize - WorldMinY) * ChunkSize * ChunkSize;
    }

    // Highest block that is not air, or WorldMinY - 1.
    int highestBlock() const noexcept
    {
        for (int y = kColumnTopY; y >= WorldMinY; --y) {
            const BlockId* layer = &blocks[static_cast<std::size_t>(y - WorldMinY) * ChunkSize * ChunkSize];
            for (int i = 0; i < ChunkSize * ChunkSize; ++i)
                if (layer[i] != Air)
                    return y;
        }
        return WorldMinY - 1;
    }

   private:
    std::size_t index(int x, int y, int z) const noexcept
    {
        return (static_cast<std::size_t>(y - WorldMinY) * ChunkSize + static_cast<std::size_t>(z - originZ)) * ChunkSize +
               static_cast<std::size_t>(x - originX);
    }

    int originX;
    int originZ;
    std::vector<BlockId> blocks;
};

}  // namespace Engine::Voxel
