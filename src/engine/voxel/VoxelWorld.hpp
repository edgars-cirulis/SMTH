#pragma once

#include "VoxelChunk.hpp"

#include <unordered_map>
#include <vector>

namespace Engine::Voxel {

class VoxelWorld {
   public:
    VoxelChunk& ensureChunk(Int3 chunkCoord);
    VoxelChunk* findChunk(Int3 chunkCoord) noexcept;
    const VoxelChunk* findChunk(Int3 chunkCoord) const noexcept;

    BlockId getBlock(int worldX, int worldY, int worldZ) const noexcept;
    bool setBlock(int worldX, int worldY, int worldZ, BlockId id);

    std::size_t chunkCount() const noexcept { return chunks.size(); }
    std::size_t blockCount() const noexcept;
    void clear() noexcept { chunks.clear(); }
    std::vector<Int3> chunkCoordinates() const;

   private:
    static Int3 worldToChunk(int x, int y, int z) noexcept;
    static Int3 worldToLocal(int x, int y, int z) noexcept;
    void markBoundaryNeighboursDirty(Int3 chunkCoord, Int3 localCoord);

    std::unordered_map<Int3, VoxelChunk, Int3Hash> chunks;
};

}  // namespace Engine::Voxel
