#include "VoxelWorld.hpp"

#include "BlockShapes.hpp"

#include <algorithm>
#include <utility>

namespace Engine::Voxel {
namespace {
template <typename Function>
void forEachNeighbour(Int3 coord, Function&& function)
{
    for (int z = -1; z <= 1; ++z) {
        for (int y = -1; y <= 1; ++y) {
            for (int x = -1; x <= 1; ++x) {
                if (x == 0 && y == 0 && z == 0)
                    continue;
                function(Int3{ coord.x + x, coord.y + y, coord.z + z });
            }
        }
    }
}

constexpr bool affectsNeighbour(int local, int offset) noexcept
{
    return offset == 0 || (offset == -1 && local == 0) || (offset == 1 && local == ChunkSize - 1);
}

constexpr Int3 chunkOf(int x, int y, int z)
{
    return { floorDiv(x, ChunkSize), floorDiv(y, ChunkSize), floorDiv(z, ChunkSize) };
}
}

VoxelChunk& VoxelWorld::ensureChunk(Int3 coord)
{
    meshCandidates.insert(coord);
    return chunks.try_emplace(coord).first->second;
}

bool VoxelWorld::insertChunk(Int3 coord, VoxelChunk chunk)
{
    const auto [it, inserted] = chunks.try_emplace(coord, std::move(chunk));
    if (!inserted)
        return false;
    meshCandidates.insert(coord);
    it->second.markMeshDirty();
    markNeighboursDirty(coord);
    return true;
}

bool VoxelWorld::insertNode(ChunkNode&& node)
{
    if (node.empty())
        return false;
    const Int3 coord = node.key();
    auto result = chunks.insert(std::move(node));
    if (!result.inserted)
        return false;
    meshCandidates.insert(coord);
    result.position->second.markMeshDirty();
    markNeighboursDirty(coord);
    return true;
}

VoxelWorld::ChunkNode VoxelWorld::extractNode(Int3 coord)
{
    ChunkNode node = chunks.extract(coord);
    if (node.empty())
        return node;
    meshCandidates.erase(coord);
    markNeighboursDirty(coord);
    return node;
}

std::optional<VoxelChunk> VoxelWorld::extractChunk(Int3 coord)
{
    auto node = chunks.extract(coord);
    if (node.empty())
        return std::nullopt;
    meshCandidates.erase(coord);
    markNeighboursDirty(coord);
    return std::move(node.mapped());
}

void VoxelWorld::fillColumnBelow(int x, int y, int z)
{
    Int3 coord = chunkOf(x, y, z);
    for (--coord.y; coord.y >= WorldMinChunkY && !findChunk(coord); --coord.y)
        ensureChunk(coord);
}

void VoxelWorld::markDirty(Int3 coord)
{
    if (VoxelChunk* chunk = findChunk(coord)) {
        chunk->markMeshDirty();
        meshCandidates.insert(coord);
    }
}

void VoxelWorld::markNeighboursDirty(Int3 coord)
{
    forEachNeighbour(coord, [this](Int3 neighbour) { markDirty(neighbour); });
}

VoxelChunk* VoxelWorld::findChunk(Int3 coord) noexcept
{
    const auto it = chunks.find(coord);
    return it == chunks.end() ? nullptr : &it->second;
}

const VoxelChunk* VoxelWorld::findChunk(Int3 coord) const noexcept
{
    const auto it = chunks.find(coord);
    return it == chunks.end() ? nullptr : &it->second;
}

std::uint64_t VoxelWorld::meshRevisionToken(Int3 coord) const noexcept
{
    std::uint64_t hash = 1469598103934665603ull;
    const auto add = [&](Int3 c) {
        const VoxelChunk* chunk = findChunk(c);
        const std::uint64_t revision = chunk ? chunk->meshRevision() : 0ull;
        hash ^= revision + 0x9e3779b97f4a7c15ull + (static_cast<std::uint64_t>(static_cast<std::uint32_t>(c.x)) << 1) +
                (static_cast<std::uint64_t>(static_cast<std::uint32_t>(c.y)) << 17) +
                (static_cast<std::uint64_t>(static_cast<std::uint32_t>(c.z)) << 33);
        hash *= 1099511628211ull;
    };
    add(coord);
    forEachNeighbour(coord, add);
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

    const auto columnLoaded = [&](int x, int z) {
        for (int cy = WorldMinChunkY; cy <= WorldMaxChunkY; ++cy)
            if (findChunk({ x, cy, z }))
                return true;
        return false;
    };
    constexpr std::array<std::array<int, 2>, 4> sideOffsets{ { { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } } };
    for (std::size_t side = 0; side < sideOffsets.size(); ++side)
        if (!columnLoaded(coord.x + sideOffsets[side][0], coord.z + sideOffsets[side][1]))
            snapshot.unloadedSides = static_cast<std::uint8_t>(snapshot.unloadedSides | (1u << side));

    std::array<const VoxelChunk*, 27> sections{};
    for (int dz = -1; dz <= 1; ++dz)
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx)
                sections[static_cast<std::size_t>((dx + 1) + 3 * ((dy + 1) + 3 * (dz + 1)))] =
                    findChunk({ coord.x + dx, coord.y + dy, coord.z + dz });

    const auto sectionOffset = [](int local) { return local < 0 ? -1 : (local >= ChunkSize ? 1 : 0); };
    for (int y = -1; y <= ChunkSize; ++y) {
        const int dy = sectionOffset(y);
        const bool inBounds = coord.y * ChunkSize + y >= WorldMinY && coord.y * ChunkSize + y <= WorldMaxY;
        for (int z = -1; z <= ChunkSize; ++z) {
            const int dz = sectionOffset(z);
            const std::size_t first = VoxelChunkSnapshot::index(-1, y, z);
            const auto sectionAt = [&](int dx) { return sections[static_cast<std::size_t>((dx + 1) + 3 * ((dy + 1) + 3 * (dz + 1)))]; };
            const VoxelChunk* middle = inBounds ? sectionAt(0) : nullptr;
            const VoxelChunk* before = inBounds ? sectionAt(-1) : nullptr;
            const VoxelChunk* after = inBounds ? sectionAt(1) : nullptr;
            const int localY = y - dy * ChunkSize;
            const int localZ = z - dz * ChunkSize;

            const auto copyCell = [&](std::size_t at, const VoxelChunk* section, int localX) {
                if (!section) {
                    snapshot.blocks[at] = Air;
                    snapshot.light[at] = kUnknownLight;
                    return;
                }
                const std::size_t local = VoxelChunk::indexOf(localX, localY, localZ);
                snapshot.blocks[at] = section->data()[local];
                snapshot.light[at] = section->lightData()[local];
            };
            copyCell(first, before, ChunkSize - 1);
            if (middle) {
                const std::size_t local = VoxelChunk::indexOf(0, localY, localZ);
                std::copy_n(middle->data().begin() + static_cast<std::ptrdiff_t>(local), ChunkSize,
                            snapshot.blocks.begin() + static_cast<std::ptrdiff_t>(first + 1));
                std::copy_n(middle->lightData().begin() + static_cast<std::ptrdiff_t>(local), ChunkSize,
                            snapshot.light.begin() + static_cast<std::ptrdiff_t>(first + 1));
            } else {
                std::fill_n(snapshot.blocks.begin() + static_cast<std::ptrdiff_t>(first + 1), ChunkSize, Air);
                std::fill_n(snapshot.light.begin() + static_cast<std::ptrdiff_t>(first + 1), ChunkSize, kUnknownLight);
            }
            copyCell(first + ChunkSize + 1, after, 0);
        }
    }
    return snapshot;
}

bool VoxelWorld::markChunkMeshClean(Int3 coord, std::uint64_t revisionToken) noexcept
{
    const auto found = chunks.find(coord);
    if (found == chunks.end() || meshRevisionToken(coord) != revisionToken)
        return false;
    found->second.clearDirty();
    return true;
}

BlockId VoxelWorld::getBlock(int x, int y, int z) const noexcept
{
    if (!isInsideWorld(x, y, z))
        return Air;
    const VoxelChunk* chunk = findChunk(chunkOf(x, y, z));
    return chunk ? chunk->get(floorMod(x, ChunkSize), floorMod(y, ChunkSize), floorMod(z, ChunkSize)) : Air;
}

bool VoxelWorld::setBlock(int x, int y, int z, BlockId id)
{
    if (!isInsideWorld(x, y, z))
        return false;
    const Int3 coord = chunkOf(x, y, z);
    if (id == Air && !findChunk(coord))
        return false;

    const Int3 local{ floorMod(x, ChunkSize), floorMod(y, ChunkSize), floorMod(z, ChunkSize) };
    if (!ensureChunk(coord).set(local.x, local.y, local.z, id))
        return false;

    for (int dz = -1; dz <= 1; ++dz) {
        if (!affectsNeighbour(local.z, dz))
            continue;
        for (int dy = -1; dy <= 1; ++dy) {
            if (!affectsNeighbour(local.y, dy))
                continue;
            for (int dx = -1; dx <= 1; ++dx) {
                if (!affectsNeighbour(local.x, dx) || (dx == 0 && dy == 0 && dz == 0))
                    continue;
                markDirty({ coord.x + dx, coord.y + dy, coord.z + dz });
            }
        }
    }
    return true;
}

std::uint8_t VoxelWorld::getLight(int x, int y, int z) const noexcept
{
    if (!isInsideWorld(x, y, z))
        return kUnknownLight;
    const VoxelChunk* chunk = findChunk(chunkOf(x, y, z));
    return chunk ? chunk->light(floorMod(x, ChunkSize), floorMod(y, ChunkSize), floorMod(z, ChunkSize)) : kUnknownLight;
}

void VoxelWorld::markLightChanged(Int3 coord)
{
    markDirty(coord);
    markNeighboursDirty(coord);
}

std::size_t VoxelWorld::dirtyChunkCount() const noexcept
{
    return static_cast<std::size_t>(std::count_if(meshCandidates.begin(), meshCandidates.end(), [this](Int3 coord) {
        const VoxelChunk* chunk = findChunk(coord);
        return chunk && chunk->dirtyMesh();
    }));
}

BoxList BlockView::boxes(int x, int y, int z, BoxKind kind)
{
    const BlockId id = get(x, y, z);
    const BlockDefinition& definition = blockDefinition(id);
    if (definition.isShaped())
        return shapeBoxes(id, kind, [&](int dx, int dy, int dz) { return get(x + dx, y + dy, z + dz); });
    BoxList list;
    if (kind == BoxKind::Collision ? definition.solid : (id != Air && !isWater(id)))
        list.add(0, 0, 0, 16, 16, 16);
    return list;
}

std::size_t VoxelWorld::blockCount() const noexcept
{
    std::size_t count = 0;
    for (const auto& [coord, chunk] : chunks)
        count += chunk.nonAirCount();
    return count;
}

std::vector<Int3> VoxelWorld::chunkCoordinates() const
{
    std::vector<Int3> result;
    result.reserve(chunks.size());
    for (const auto& [coord, chunk] : chunks)
        result.push_back(coord);
    std::sort(result.begin(), result.end(), chunkOrder);
    return result;
}
}
