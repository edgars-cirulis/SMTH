#pragma once

#include "ColumnBuffer.hpp"
#include "Terrain.hpp"

namespace Engine::Voxel {

struct OverworldConfig;

struct FeatureStats {
    std::size_t trees = 0;
    std::size_t oreBlocks = 0;
};

// Ore veins and blobs of other kinds of stone. A vein belongs to a 16 x 16 x 16 section and
// may reach into the sections around it; each column asks the nine columns around it for the
// veins that reach into it, so the veins are the same whichever column is made first.
// Call after the stone and deepslate are in place.
void placeOres(ColumnBuffer& column, const OverworldConfig& config, FeatureStats& stats);

// Trees, cacti and ice spikes. A tree belongs to a 4 x 4 cell of the world and is cut off by
// the border of the column when it reaches over it, for the same reason. Call after the surface
// is in place.
void placeTrees(ColumnBuffer& column, const OverworldConfig& config, const TerrainModel& terrain, FeatureStats& stats);

}  // namespace Engine::Voxel
