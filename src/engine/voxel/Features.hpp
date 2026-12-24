#pragma once

#include "Biomes.hpp"
#include "ColumnBuffer.hpp"
#include "Terrain.hpp"

#include <span>

namespace Engine::Voxel {
struct OverworldConfig;

struct FeatureStats {
    std::size_t trees = 0;
    std::size_t oreBlocks = 0;
    std::size_t plants = 0;
    std::size_t rockBlocks = 0;
    std::size_t villagePieces = 0;
    std::size_t pondBlocks = 0;
};

void placeOres(ColumnBuffer& column, const OverworldConfig& config, FeatureStats& stats);

void placeTrees(ColumnBuffer& column, const OverworldConfig& config, const TerrainModel& terrain, FeatureStats& stats);

void placeRocks(ColumnBuffer& column, const OverworldConfig& config, const TerrainModel& terrain, FeatureStats& stats);

void placeGroundCover(ColumnBuffer& column,
                      const OverworldConfig& config,
                      const TerrainModel& terrain,
                      std::span<const int> tops,
                      std::span<const ColumnInfo> infos,
                      FeatureStats& stats);
}
