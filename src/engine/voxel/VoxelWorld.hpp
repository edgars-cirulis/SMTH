#pragma once

#include "BlockShape.hpp"
#include "VoxelChunk.hpp"

#include <array>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace Engine::Voxel {
inline constexpr int ChunkSnapshotSize = ChunkSize + 2;

inline constexpr std::uint8_t kUnknownLight = 0xFF;

struct VoxelChunkSnapshot {
    Int3 coordinate{};
    std::uint64_t revisionToken = 0;
    bool hasCenterChunk = false;
    std::array<BlockId, ChunkSnapshotSize * ChunkSnapshotSize * ChunkSnapshotSize> blocks{};
    std::array<std::uint8_t, ChunkSnapshotSize * ChunkSnapshotSize * ChunkSnapshotSize> light{};
    std::uint8_t unloadedSides = 0;

    static constexpr std::size_t index(int x, int y, int z) noexcept
    {
        return static_cast<std::size_t>((x + 1) + ChunkSnapshotSize * ((z + 1) + ChunkSnapshotSize * (y + 1)));
    }
    BlockId get(int x, int y, int z) const noexcept { return blocks[index(x, y, z)]; }
    std::uint8_t lightAt(int x, int y, int z) const noexcept { return light[index(x, y, z)]; }
    bool sideUnloaded(int axis, int sign) const noexcept
    {
        return axis != 1 && (unloadedSides & (1u << (axis == 0 ? 0 : 2) << (sign > 0 ? 1 : 0))) != 0;
    }
};

class VoxelWorld {
   public:
    using ChunkMap = std::unordered_map<Int3, VoxelChunk, Int3Hash>;
    using ChunkNode = ChunkMap::node_type;

    VoxelChunk& ensureChunk(Int3 coord);
    void fillColumnBelow(int x, int y, int z);
    bool insertChunk(Int3 coord, VoxelChunk chunk);
    bool insertNode(ChunkNode&& node);
    std::optional<VoxelChunk> extractChunk(Int3 coord);
    ChunkNode extractNode(Int3 coord);
    VoxelChunk* findChunk(Int3 coord) noexcept;
    const VoxelChunk* findChunk(Int3 coord) const noexcept;

    template <class Visit>
    void forEachDirtyChunk(Visit&& visit)
    {
        for (auto it = meshCandidates.begin(); it != meshCandidates.end();) {
            const auto found = chunks.find(*it);
            if (found == chunks.end() || !found->second.dirtyMesh()) {
                it = meshCandidates.erase(it);
                continue;
            }
            visit(*it, found->second);
            ++it;
        }
    }

    VoxelChunkSnapshot snapshotChunk(Int3 coord) const;
    std::uint64_t meshRevisionToken(Int3 coord) const noexcept;
    bool markChunkMeshClean(Int3 coord, std::uint64_t revisionToken) noexcept;

    BlockId getBlock(int x, int y, int z) const noexcept;
    bool setBlock(int x, int y, int z, BlockId id);
    std::uint8_t getLight(int x, int y, int z) const noexcept;
    void markLightChanged(Int3 coord);

    std::size_t chunkCount() const noexcept { return chunks.size(); }
    template <typename Wanted>
    std::size_t dirtyChunkCount(Wanted&& wanted) const
    {
        std::size_t count = 0;
        for (const Int3 coord : meshCandidates) {
            const auto found = chunks.find(coord);
            count += found != chunks.end() && found->second.dirtyMesh() && wanted(coord) ? 1 : 0;
        }
        return count;
    }
    std::size_t blockCount() const noexcept;
    void clear() noexcept
    {
        chunks.clear();
        meshCandidates.clear();
    }

    const ChunkMap& allChunks() const noexcept { return chunks; }
    std::vector<Int3> chunkCoordinates() const;

    void markDirty(Int3 coord);

   private:
    void markNeighboursDirty(Int3 coord);

    ChunkMap chunks;
    std::unordered_set<Int3, Int3Hash> meshCandidates;
};

class BlockView {
   public:
    explicit BlockView(const VoxelWorld& world) noexcept : world(world) {}

    BlockId get(int x, int y, int z)
    {
        if (!isInsideWorld(x, y, z))
            return Air;
        const Int3 coord{ floorDiv(x, ChunkSize), floorDiv(y, ChunkSize), floorDiv(z, ChunkSize) };
        if (!cached || coord != section) {
            chunk = world.findChunk(coord);
            section = coord;
            cached = true;
        }
        return chunk ? chunk->data()[VoxelChunk::indexOf(floorMod(x, ChunkSize), floorMod(y, ChunkSize), floorMod(z, ChunkSize))] : Air;
    }

    bool columnLoaded(int chunkX, int chunkZ)
    {
        if (!columnCached || chunkX != column.x || chunkZ != column.z) {
            column = { chunkX, chunkZ };
            loaded = world.findChunk({ chunkX, TerrainMinChunkY, chunkZ }) != nullptr;
            columnCached = true;
        }
        return loaded;
    }

    BoxList boxes(int x, int y, int z, BoxKind kind);

   private:
    const VoxelWorld& world;
    const VoxelChunk* chunk = nullptr;
    Int3 section{};
    ColumnPosition column{};
    bool cached = false;
    bool columnCached = false;
    bool loaded = false;
};

constexpr bool chunkOrder(const Int3& a, const Int3& b) noexcept
{
    if (a.y != b.y)
        return a.y < b.y;
    if (a.z != b.z)
        return a.z < b.z;
    return a.x < b.x;
}
}
