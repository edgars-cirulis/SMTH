#include "ChunkVisibility.hpp"

#include "Blocks.hpp"

#include <algorithm>

namespace Engine::Voxel {
namespace {
constexpr int kSize = ChunkSize;

constexpr int cellOf(int x, int y, int z) noexcept
{
    return x + kSize * (z + kSize * y);
}
}

FaceConnectivity computeFaceConnectivity(const VoxelChunkSnapshot& snapshot)
{
    if (!snapshot.hasCenterChunk)
        return kAllFacesConnected;

    std::array<bool, ChunkBlockCount> blocked{};
    int blockedCount = 0;
    for (int y = 0; y < kSize; ++y)
        for (int z = 0; z < kSize; ++z)
            for (int x = 0; x < kSize; ++x) {
                const bool opaque = blockDefinition(snapshot.get(x, y, z)).occludesFaces;
                blocked[static_cast<std::size_t>(cellOf(x, y, z))] = opaque;
                blockedCount += opaque ? 1 : 0;
            }
    if (blockedCount == 0)
        return kAllFacesConnected;
    if (blockedCount == ChunkBlockCount)
        return 0;

    FaceConnectivity result = 0;
    std::array<std::uint16_t, ChunkBlockCount> stack{};
    for (int start = 0; start < ChunkBlockCount && result != kAllFacesConnected; ++start) {
        if (blocked[static_cast<std::size_t>(start)])
            continue;
        unsigned touched = 0;
        std::size_t top = 0;
        stack[top++] = static_cast<std::uint16_t>(start);
        blocked[static_cast<std::size_t>(start)] = true;
        while (top > 0) {
            const int cell = stack[--top];
            const int x = cell % kSize;
            const int z = (cell / kSize) % kSize;
            const int y = cell / (kSize * kSize);
            if (x == 0)
                touched |= 1u << 0;
            if (x == kSize - 1)
                touched |= 1u << 1;
            if (y == 0)
                touched |= 1u << 2;
            if (y == kSize - 1)
                touched |= 1u << 3;
            if (z == 0)
                touched |= 1u << 4;
            if (z == kSize - 1)
                touched |= 1u << 5;

            const auto visit = [&](int nx, int ny, int nz) {
                const int next = cellOf(nx, ny, nz);
                if (blocked[static_cast<std::size_t>(next)])
                    return;
                blocked[static_cast<std::size_t>(next)] = true;
                stack[top++] = static_cast<std::uint16_t>(next);
            };
            if (x > 0)
                visit(x - 1, y, z);
            if (x < kSize - 1)
                visit(x + 1, y, z);
            if (y > 0)
                visit(x, y - 1, z);
            if (y < kSize - 1)
                visit(x, y + 1, z);
            if (z > 0)
                visit(x, y, z - 1);
            if (z < kSize - 1)
                visit(x, y, z + 1);
        }
        for (int a = 0; a < kChunkFaces; ++a)
            for (int b = a + 1; b < kChunkFaces; ++b)
                if ((touched & (1u << a)) != 0 && (touched & (1u << b)) != 0)
                    result = static_cast<FaceConnectivity>(result | (1u << faceLinkBit(a, b)));
    }
    return result;
}

namespace {
std::size_t wrapWidth(int radiusChunks)
{
    std::size_t width = 1;
    while (width < static_cast<std::size_t>(std::max(radiusChunks, 1)) * 2 + 3)
        width *= 2;
    return width;
}
}

ChunkVisibilityGraph::ChunkVisibilityGraph(int radiusChunks)
    : width(wrapWidth(radiusChunks)), wrapMask(width - 1), slots(width * width * kLayers)
{}

std::array<std::uint8_t, kChunkFaces> ChunkVisibilityGraph::exitsOf(FaceConnectivity connectivity) noexcept
{
    std::array<std::uint8_t, kChunkFaces> exits{};
    for (int from = 0; from < kChunkFaces; ++from)
        for (int to = 0; to < kChunkFaces; ++to)
            if (facesConnected(connectivity, from, to))
                exits[static_cast<std::size_t>(from)] = static_cast<std::uint8_t>(exits[static_cast<std::size_t>(from)] | (1u << to));
    return exits;
}

ChunkVisibilityGraph::Slot& ChunkVisibilityGraph::claim(Int3 coord) noexcept
{
    Slot& slot = slots[slotIndex(coord)];
    if (!slot.occupied || slot.coord != coord) {
        slot = {};
        slot.coord = coord;
        slot.occupied = true;
        slot.exitsFrom = exitsOf(kAllFacesConnected);
    }
    return slot;
}

void ChunkVisibilityGraph::set(Int3 coord, FaceConnectivity connectivity)
{
    if (coord.y < WorldMinChunkY || coord.y > WorldMaxChunkY)
        return;
    Slot& slot = claim(coord);
    slot.known = true;
    slot.connectivity = connectivity;
    slot.exitsFrom = exitsOf(connectivity);
}

void ChunkVisibilityGraph::erase(Int3 coord)
{
    if (coord.y < WorldMinChunkY || coord.y > WorldMaxChunkY)
        return;
    Slot& slot = slots[slotIndex(coord)];
    if (slot.occupied && slot.coord == coord) {
        slot.known = false;
        slot.connectivity = kAllFacesConnected;
        slot.exitsFrom = exitsOf(kAllFacesConnected);
    }
}

bool ChunkVisibilityGraph::known(Int3 coord) const noexcept
{
    if (coord.y < WorldMinChunkY || coord.y > WorldMaxChunkY)
        return false;
    const Slot& slot = slots[slotIndex(coord)];
    return slot.occupied && slot.coord == coord && slot.known;
}

FaceConnectivity ChunkVisibilityGraph::connectivity(Int3 coord) const noexcept
{
    if (coord.y < WorldMinChunkY || coord.y > WorldMaxChunkY)
        return kAllFacesConnected;
    const Slot& slot = slots[slotIndex(coord)];
    return slot.occupied && slot.coord == coord && slot.known ? slot.connectivity : kAllFacesConnected;
}

bool ChunkVisibilityGraph::reached(Int3 coord) const noexcept
{
    if (coord.y < WorldMinChunkY || coord.y > WorldMaxChunkY)
        return false;
    const Slot& slot = slots[slotIndex(coord)];
    return slot.occupied && slot.coord == coord && slot.reachedStamp == stamp && stamp != 0;
}
}
