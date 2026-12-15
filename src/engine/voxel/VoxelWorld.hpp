#pragma once

#include "VoxelChunk.hpp"

#include <array>
#include <optional>
#include <unordered_map>
#include <vector>

namespace Engine::Voxel {

inline constexpr int ChunkSnapshotSize = ChunkSize + 2;
inline constexpr int ChunkSnapshotBlockCount = ChunkSnapshotSize * ChunkSnapshotSize * ChunkSnapshotSize;

// Immutable 18^3 neighborhood captured on the owner thread. Worker threads mesh
// this snapshot without reading mutable world state.
struct VoxelChunkSnapshot {
    Int3 coordinate{};
    std::uint64_t revisionToken = 0;
    bool hasCenterChunk = false;
    std::array<BlockId, ChunkSnapshotBlockCount> blocks{};

    BlockId getBlock(int worldX, int worldY, int worldZ) const noexcept
    {
        const int lx = worldX - (coordinate.x * ChunkSize - 1);
        const int ly = worldY - (coordinate.y * ChunkSize - 1);
        const int lz = worldZ - (coordinate.z * ChunkSize - 1);
        if (lx < 0 || lx >= ChunkSnapshotSize || ly < 0 || ly >= ChunkSnapshotSize || lz < 0 || lz >= ChunkSnapshotSize)
            return Air;
        return blocks[static_cast<std::size_t>(lx + ChunkSnapshotSize * (lz + ChunkSnapshotSize * ly))];
    }
};

class VoxelWorld {
   public:
    VoxelChunk& ensureChunk(Int3 chunkCoord);
    bool insertChunk(Int3 chunkCoord, VoxelChunk chunk);
    std::optional<VoxelChunk> extractChunk(Int3 chunkCoord);
    VoxelChunkSnapshot snapshotChunk(Int3 chunkCoord) const;
    std::uint64_t meshRevisionToken(Int3 chunkCoord) const noexcept;
    bool markChunkMeshClean(Int3 chunkCoord, std::uint64_t revisionToken) noexcept;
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
