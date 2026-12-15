#include "VoxelWorld.hpp"

#include <algorithm>

namespace Engine::Voxel {

Int3 VoxelWorld::worldToChunk(int x, int y, int z) noexcept
{
    return { floorDiv(x, ChunkSize), floorDiv(y, ChunkSize), floorDiv(z, ChunkSize) };
}

Int3 VoxelWorld::worldToLocal(int x, int y, int z) noexcept
{
    return { floorMod(x, ChunkSize), floorMod(y, ChunkSize), floorMod(z, ChunkSize) };
}

VoxelChunk& VoxelWorld::ensureChunk(Int3 chunkCoord)
{
    return chunks.try_emplace(chunkCoord).first->second;
}

bool VoxelWorld::insertChunk(Int3 chunkCoord, VoxelChunk chunk)
{
    auto [it, inserted] = chunks.try_emplace(chunkCoord, std::move(chunk));
    if (!inserted)
        return false;
    it->second.markMeshDirty();
    // Insertion can expose faces on every side.
    const Int3 neighbours[] = { { chunkCoord.x - 1, chunkCoord.y, chunkCoord.z }, { chunkCoord.x + 1, chunkCoord.y, chunkCoord.z },
                                { chunkCoord.x, chunkCoord.y - 1, chunkCoord.z }, { chunkCoord.x, chunkCoord.y + 1, chunkCoord.z },
                                { chunkCoord.x, chunkCoord.y, chunkCoord.z - 1 }, { chunkCoord.x, chunkCoord.y, chunkCoord.z + 1 } };
    for (const Int3 n : neighbours)
        if (VoxelChunk* adjacent = findChunk(n))
            adjacent->markMeshDirty();
    return true;
}

std::optional<VoxelChunk> VoxelWorld::extractChunk(Int3 chunkCoord)
{
    const auto it = chunks.find(chunkCoord);
    if (it == chunks.end())
        return std::nullopt;
    VoxelChunk result = std::move(it->second);
    chunks.erase(it);
    const Int3 neighbours[] = { { chunkCoord.x - 1, chunkCoord.y, chunkCoord.z }, { chunkCoord.x + 1, chunkCoord.y, chunkCoord.z },
                                { chunkCoord.x, chunkCoord.y - 1, chunkCoord.z }, { chunkCoord.x, chunkCoord.y + 1, chunkCoord.z },
                                { chunkCoord.x, chunkCoord.y, chunkCoord.z - 1 }, { chunkCoord.x, chunkCoord.y, chunkCoord.z + 1 } };
    for (const Int3 n : neighbours)
        if (VoxelChunk* adjacent = findChunk(n))
            adjacent->markMeshDirty();
    return result;
}

std::uint64_t VoxelWorld::meshRevisionToken(Int3 coord) const noexcept
{
    // Include center + six face-neighbour revisions. Only those blocks can
    // affect a chunk's exposed-face mesh, so corner/edge neighbours are omitted.
    const Int3 neighbours[] = { { coord.x, coord.y, coord.z },     { coord.x - 1, coord.y, coord.z }, { coord.x + 1, coord.y, coord.z },
                                { coord.x, coord.y - 1, coord.z }, { coord.x, coord.y + 1, coord.z }, { coord.x, coord.y, coord.z - 1 },
                                { coord.x, coord.y, coord.z + 1 } };
    std::uint64_t hash = 1469598103934665603ull;
    for (const Int3 n : neighbours) {
        const VoxelChunk* chunk = findChunk(n);
        const std::uint64_t revision = chunk ? chunk->meshRevision() : 0ull;
        hash ^= revision + 0x9e3779b97f4a7c15ull + (static_cast<std::uint64_t>(static_cast<std::uint32_t>(n.x)) << 1) +
                (static_cast<std::uint64_t>(static_cast<std::uint32_t>(n.y)) << 17) +
                (static_cast<std::uint64_t>(static_cast<std::uint32_t>(n.z)) << 33);
        hash *= 1099511628211ull;
    }
    return hash;
}

VoxelChunkSnapshot VoxelWorld::snapshotChunk(Int3 coord) const
{
    VoxelChunkSnapshot snapshot{};
    snapshot.coordinate = coord;
    snapshot.hasCenterChunk = findChunk(coord) != nullptr;
    snapshot.revisionToken = meshRevisionToken(coord);
    if (!snapshot.hasCenterChunk)
        return snapshot;

    const int originX = coord.x * ChunkSize - 1;
    const int originY = coord.y * ChunkSize - 1;
    const int originZ = coord.z * ChunkSize - 1;
    for (int y = 0; y < ChunkSnapshotSize; ++y) {
        for (int z = 0; z < ChunkSnapshotSize; ++z) {
            for (int x = 0; x < ChunkSnapshotSize; ++x) {
                const auto index = static_cast<std::size_t>(x + ChunkSnapshotSize * (z + ChunkSnapshotSize * y));
                snapshot.blocks[index] = getBlock(originX + x, originY + y, originZ + z);
            }
        }
    }
    return snapshot;
}

bool VoxelWorld::markChunkMeshClean(Int3 coord, std::uint64_t token) noexcept
{
    VoxelChunk* chunk = findChunk(coord);
    if (!chunk || meshRevisionToken(coord) != token)
        return false;
    chunk->clearDirty();
    return true;
}

VoxelChunk* VoxelWorld::findChunk(Int3 chunkCoord) noexcept
{
    const auto it = chunks.find(chunkCoord);
    return it == chunks.end() ? nullptr : &it->second;
}

const VoxelChunk* VoxelWorld::findChunk(Int3 chunkCoord) const noexcept
{
    const auto it = chunks.find(chunkCoord);
    return it == chunks.end() ? nullptr : &it->second;
}

BlockId VoxelWorld::getBlock(int worldX, int worldY, int worldZ) const noexcept
{
    const Int3 chunkCoord = worldToChunk(worldX, worldY, worldZ);
    const Int3 local = worldToLocal(worldX, worldY, worldZ);
    const VoxelChunk* chunk = findChunk(chunkCoord);
    return chunk ? chunk->get(local.x, local.y, local.z) : Air;
}

bool VoxelWorld::setBlock(int worldX, int worldY, int worldZ, BlockId id)
{
    const Int3 chunkCoord = worldToChunk(worldX, worldY, worldZ);
    const Int3 local = worldToLocal(worldX, worldY, worldZ);
    if (id == Air && !findChunk(chunkCoord))
        return false;
    VoxelChunk& chunk = ensureChunk(chunkCoord);
    const bool changed = chunk.set(local.x, local.y, local.z, id);
    if (changed)
        markBoundaryNeighboursDirty(chunkCoord, local);
    return changed;
}

void VoxelWorld::markBoundaryNeighboursDirty(Int3 coord, Int3 local)
{
    // Neighbour chunk's face visibility changed when a boundary voxel changes.
    const auto mark = [&](Int3 neighbour) {
        if (VoxelChunk* chunk = findChunk(neighbour)) {
            // set() intentionally rejects out-of-range coordinates; using a
            // dedicated marker avoids changing block data for mesh invalidation.
            chunk->markMeshDirty();
        }
    };
    if (local.x == 0)
        mark({ coord.x - 1, coord.y, coord.z });
    if (local.x == ChunkSize - 1)
        mark({ coord.x + 1, coord.y, coord.z });
    if (local.y == 0)
        mark({ coord.x, coord.y - 1, coord.z });
    if (local.y == ChunkSize - 1)
        mark({ coord.x, coord.y + 1, coord.z });
    if (local.z == 0)
        mark({ coord.x, coord.y, coord.z - 1 });
    if (local.z == ChunkSize - 1)
        mark({ coord.x, coord.y, coord.z + 1 });
}

std::size_t VoxelWorld::blockCount() const noexcept
{
    std::size_t count = 0;
    for (const auto& [coord, chunk] : chunks) {
        (void)coord;
        count += chunk.nonAirCount();
    }
    return count;
}

std::vector<Int3> VoxelWorld::chunkCoordinates() const
{
    std::vector<Int3> result;
    result.reserve(chunks.size());
    for (const auto& [coord, chunk] : chunks) {
        (void)chunk;
        result.push_back(coord);
    }
    std::sort(result.begin(), result.end(), [](const Int3& a, const Int3& b) {
        if (a.y != b.y)
            return a.y < b.y;
        if (a.z != b.z)
            return a.z < b.z;
        return a.x < b.x;
    });
    return result;
}

}  // namespace Engine::Voxel
