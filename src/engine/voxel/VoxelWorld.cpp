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
