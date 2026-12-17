#pragma once

#include "VoxelChunk.hpp"

#include <array>
#include <optional>
#include <unordered_map>
#include <vector>

namespace Engine::Voxel {

inline constexpr int ChunkSnapshotSize = ChunkSize + 2;

// Copy of one chunk plus a one-block border of its neighbours. Mesh workers read
// this instead of the live world.
struct VoxelChunkSnapshot {
    Int3 coordinate{};
    std::uint64_t revisionToken = 0;
    bool hasCenterChunk = false;
    std::array<BlockId, ChunkSnapshotSize * ChunkSnapshotSize * ChunkSnapshotSize> blocks{};

    // Chunk-local coordinates in [-1, ChunkSize].
    static constexpr std::size_t index(int x, int y, int z) noexcept
    {
        return static_cast<std::size_t>((x + 1) + ChunkSnapshotSize * ((z + 1) + ChunkSnapshotSize * (y + 1)));
    }
    BlockId get(int x, int y, int z) const noexcept { return blocks[index(x, y, z)]; }
};

class VoxelWorld {
   public:
    VoxelChunk& ensureChunk(Int3 coord);
    bool insertChunk(Int3 coord, VoxelChunk chunk);
    std::optional<VoxelChunk> extractChunk(Int3 coord);
    VoxelChunk* findChunk(Int3 coord) noexcept;
    const VoxelChunk* findChunk(Int3 coord) const noexcept;

    VoxelChunkSnapshot snapshotChunk(Int3 coord) const;
    // Changes whenever blocks in the chunk or its one-voxel dependency halo change.
    std::uint64_t meshRevisionToken(Int3 coord) const noexcept;
    bool markChunkMeshClean(Int3 coord, std::uint64_t revisionToken) noexcept;

    // World block coordinates. Out-of-bounds and unloaded blocks read as air.
    BlockId getBlock(int x, int y, int z) const noexcept;
    bool setBlock(int x, int y, int z, BlockId id);

    std::size_t chunkCount() const noexcept { return chunks.size(); }
    std::size_t blockCount() const noexcept;
    void clear() noexcept { chunks.clear(); }

    const std::unordered_map<Int3, VoxelChunk, Int3Hash>& allChunks() const noexcept { return chunks; }
    // Sorted by y, then z, then x.
    std::vector<Int3> chunkCoordinates() const;

   private:
    void markNeighboursDirty(Int3 coord) noexcept;

    std::unordered_map<Int3, VoxelChunk, Int3Hash> chunks;
};

// Ordering used wherever chunk processing order should be deterministic.
constexpr bool chunkOrder(const Int3& a, const Int3& b) noexcept
{
    if (a.y != b.y)
        return a.y < b.y;
    if (a.z != b.z)
        return a.z < b.z;
    return a.x < b.x;
}

}  // namespace Engine::Voxel
