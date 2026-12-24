#pragma once

#include "ColumnBuffer.hpp"
#include "Terrain.hpp"
#include "WorldGenerator.hpp"

#include <cstdint>
#include <optional>

namespace Engine::Voxel {
inline constexpr int kWaystoneRegion = 288;
inline constexpr int kWaystoneReach = 6;

struct WaystoneSite {
    int x = 0;
    int z = 0;
    int groundY = 0;
    std::uint32_t seed = 0;

    Int3 heart() const noexcept { return { x, groundY + 3, z }; }
};

constexpr int waystoneRegionOf(int coordinate) noexcept
{
    return floorDiv(coordinate, kWaystoneRegion);
}

std::optional<WaystoneSite> waystoneNear(const OverworldConfig& config, const TerrainModel& terrain, int x, int z);
std::optional<WaystoneSite> waystoneIn(const OverworldConfig& config, const TerrainModel& terrain, int regionX, int regionZ);
bool nearWaystone(const OverworldConfig& config, const TerrainModel& terrain, int x, int z, int margin);
std::size_t placeWaystones(ColumnBuffer& column, const OverworldConfig& config, const TerrainModel& terrain);
}
