#pragma once

#include "Blocks.hpp"

#include <algorithm>
#include <cstdint>
#include <utility>
#include <vector>

namespace Engine::Voxel {
class PrecipitationCeiling {
   public:
    static constexpr int kSize = 64;
    static constexpr int kReachAbove = 40;
    static constexpr int kReachBelow = 64;
    static constexpr int kFloorY = -64;
    static constexpr int kRangeY = 320;

    PrecipitationCeiling() : cells(static_cast<std::size_t>(kSize) * kSize, 0) {}

    static bool stopsPrecipitation(BlockId id) noexcept
    {
        if (id == Air || isPlant(id))
            return false;
        switch (blockDefinition(id).shape) {
            case BlockShape::Fence:
            case BlockShape::Pane:
            case BlockShape::Ladder:
            case BlockShape::Torch:
            case BlockShape::Carpet:
            case BlockShape::Lantern:
            case BlockShape::Sign:
            case BlockShape::Banner:
                return false;
            default:
                return true;
        }
    }

    static std::uint16_t encode(int y) noexcept
    {
        const int level = std::clamp(y - kFloorY + 1, 1, kRangeY);
        return static_cast<std::uint16_t>(level * 65535 / kRangeY);
    }
    static int decode(std::uint16_t texel) noexcept
    {
        if (texel == 0)
            return kFloorY - 1;
        return static_cast<int>((static_cast<std::int64_t>(texel) * kRangeY + 65534) / 65535) + kFloorY - 1;
    }

    template <class BlockAt>
    static int ceilingAt(BlockAt&& blockAt, int x, int z, int top, int bottom)
    {
        for (int y = top; y >= bottom; --y)
            if (stopsPrecipitation(blockAt(x, y, z)))
                return y;
        return bottom - 1;
    }

    template <class BlockAt>
    bool refresh(BlockAt&& blockAt, int cameraX, int cameraY, int cameraZ, int sweep)
    {
        const int top = cameraY + kReachAbove;
        const int bottom = cameraY - kReachBelow;
        bool changed = false;
        for (int dz = -2; dz <= 2; ++dz)
            for (int dx = -2; dx <= 2; ++dx)
                changed |= store(blockAt, cameraX + dx, cameraZ + dz, top, bottom);
        const int originX = cameraX - kSize / 2;
        const int originZ = cameraZ - kSize / 2;
        for (int i = 0; i < sweep; ++i) {
            cursor = (cursor + 1) % (kSize * kSize);
            changed |= store(blockAt, originX + cursor % kSize, originZ + cursor / kSize, top, bottom);
        }
        return changed;
    }

    std::uint16_t at(int x, int z) const noexcept { return cells[index(x, z)]; }
    const std::vector<std::uint16_t>& texels() const noexcept { return cells; }

   private:
    static std::size_t index(int x, int z) noexcept
    {
        const int wrappedX = ((x % kSize) + kSize) % kSize;
        const int wrappedZ = ((z % kSize) + kSize) % kSize;
        return static_cast<std::size_t>(wrappedZ) * kSize + static_cast<std::size_t>(wrappedX);
    }

    template <class BlockAt>
    bool store(BlockAt&& blockAt, int x, int z, int top, int bottom)
    {
        const int found = ceilingAt(blockAt, x, z, top, bottom);
        const std::uint16_t value = found < bottom ? std::uint16_t{ 0 } : encode(found);
        return std::exchange(cells[index(x, z)], value) != value;
    }

    std::vector<std::uint16_t> cells;
    int cursor = 0;
};
}
