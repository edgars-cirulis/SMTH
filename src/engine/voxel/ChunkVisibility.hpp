#pragma once

#include "VoxelTypes.hpp"
#include "VoxelWorld.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace Engine::Voxel {
constexpr int oppositeFace(int face) noexcept
{
    return face ^ 1;
}

inline constexpr std::array<Int3, kChunkFaces> kFaceStep{
    { { -1, 0, 0 }, { 1, 0, 0 }, { 0, -1, 0 }, { 0, 1, 0 }, { 0, 0, -1 }, { 0, 0, 1 } }
};

constexpr int faceLinkBit(int a, int b) noexcept
{
    if (a > b) {
        const int swapped = a;
        a = b;
        b = swapped;
    }
    return 5 * a - a * (a - 1) / 2 + (b - a - 1);
}

constexpr bool facesConnected(FaceConnectivity connectivity, int a, int b) noexcept
{
    return a != b && ((connectivity >> faceLinkBit(a, b)) & 1u) != 0;
}

FaceConnectivity computeFaceConnectivity(const VoxelChunkSnapshot& snapshot);

class ChunkVisibilityGraph {
   public:
    explicit ChunkVisibilityGraph(int radiusChunks);

    void set(Int3 coord, FaceConnectivity connectivity);
    void erase(Int3 coord);
    bool known(Int3 coord) const noexcept;
    FaceConnectivity connectivity(Int3 coord) const noexcept;

    template <class Accept>
    std::size_t search(Int3 start, Accept&& accept);

    bool reached(Int3 coord) const noexcept;

   private:
    struct Slot {
        Int3 coord{ 0, 0, 0 };
        bool occupied = false;
        bool known = false;
        FaceConnectivity connectivity = kAllFacesConnected;
        std::uint32_t reachedStamp = 0;
        std::uint32_t checkedStamp = 0;
        std::uint8_t exitsDone = 0;
        bool accepted = false;
        std::array<std::uint8_t, kChunkFaces> exitsFrom{};
    };
    struct Entry {
        std::uint32_t slot;
        std::uint8_t exits;
    };

    std::size_t slotIndex(Int3 coord) const noexcept
    {
        const std::size_t x = static_cast<std::uint32_t>(coord.x) & wrapMask;
        const std::size_t z = static_cast<std::uint32_t>(coord.z) & wrapMask;
        return (x * width + z) * kLayers + static_cast<std::size_t>(coord.y - WorldMinChunkY);
    }
    Slot& claim(Int3 coord) noexcept;
    static std::array<std::uint8_t, kChunkFaces> exitsOf(FaceConnectivity connectivity) noexcept;

    static constexpr std::size_t kLayers = static_cast<std::size_t>(WorldMaxChunkY - WorldMinChunkY + 1);
    std::size_t width;
    std::size_t wrapMask;
    std::vector<Slot> slots;
    std::vector<Entry> queue;
    std::uint32_t stamp = 0;
};

template <class Accept>
std::size_t ChunkVisibilityGraph::search(Int3 start, Accept&& accept)
{
    ++stamp;
    queue.clear();
    std::size_t reachedCount = 1;

    Slot& first = claim(start);
    first.reachedStamp = stamp;
    first.exitsDone = (1u << kChunkFaces) - 1;
    queue.push_back({ static_cast<std::uint32_t>(slotIndex(start)), static_cast<std::uint8_t>(first.exitsDone) });

    for (std::size_t head = 0; head < queue.size(); ++head) {
        const Entry entry = queue[head];
        const Int3 here = slots[entry.slot].coord;
        for (int exit = 0; exit < kChunkFaces; ++exit) {
            if ((entry.exits & (1u << exit)) == 0)
                continue;
            const Int3 step = kFaceStep[static_cast<std::size_t>(exit)];
            const Int3 next{ here.x + step.x, here.y + step.y, here.z + step.z };
            if (next.y < WorldMinChunkY || next.y > WorldMaxChunkY)
                continue;
            const std::size_t nextIndex = slotIndex(next);
            Slot& slot = claim(next);
            if (slot.checkedStamp != stamp) {
                slot.checkedStamp = stamp;
                slot.accepted = static_cast<bool>(accept(next));
            }
            if (!slot.accepted)
                continue;
            if (slot.reachedStamp != stamp) {
                slot.reachedStamp = stamp;
                slot.exitsDone = 0;
                ++reachedCount;
            }
            const std::uint8_t fresh =
                static_cast<std::uint8_t>(slot.exitsFrom[static_cast<std::size_t>(oppositeFace(exit))] & ~slot.exitsDone);
            if (fresh == 0)
                continue;
            slot.exitsDone = static_cast<std::uint8_t>(slot.exitsDone | fresh);
            queue.push_back({ static_cast<std::uint32_t>(nextIndex), fresh });
        }
    }
    return reachedCount;
}
}
