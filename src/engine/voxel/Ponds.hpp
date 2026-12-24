#pragma once

#include "Biomes.hpp"
#include "ColumnBuffer.hpp"
#include "Features.hpp"
#include "Terrain.hpp"

#include <cstdint>
#include <span>

namespace Engine::Voxel {
inline constexpr int kPondCell = 40;
inline constexpr int kPondReach = 10;
inline constexpr int kPondSpawnMargin = 10;

struct Pond {
    bool exists = false;
    int centerX = 0;
    int centerZ = 0;
    int radiusX = 0;
    int radiusZ = 0;
    int waterY = 0;
    Biome biome = Biome::Plains;
    std::uint32_t seed = 0;
};

Pond pondInCell(const TerrainModel& terrain, int cellX, int cellZ);

bool nearPond(const TerrainModel& terrain, int x, int z, int margin);

void placePonds(ColumnBuffer& column, const TerrainModel& terrain, std::span<int> tops, bool reeds, FeatureStats& stats);
}
