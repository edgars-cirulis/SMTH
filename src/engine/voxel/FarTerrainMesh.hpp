#pragma once

#include "Blocks.hpp"
#include "WorldGenerator.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace Engine::Voxel {

// Distant terrain is drawn as a coarse height field built from the generator's noise,
// without any chunks: square tiles of kFarTileBlocks, with one vertex every kFarCellBlocks.
inline constexpr int kFarTileBlocks = 64;
inline constexpr int kFarCellBlocks = 4;
inline constexpr int kFarCellsPerTile = kFarTileBlocks / kFarCellBlocks;
inline constexpr int kFarVerticesPerSide = kFarCellsPerTile + 1;

struct FarColor {
    std::uint8_t r = 0, g = 0, b = 0;
};
// The colour of the top of each block, by block ID. Distant terrain uses it to colour the ground.
using FarPalette = std::array<FarColor, Blocks::LastBlock + 1>;

struct FarTerrainVertex {
    float x = 0.0f, y = 0.0f, z = 0.0f;  // Blocks from the lowest corner of the tile, which is at y = 0.
    std::uint8_t color[4]{};             // rgb; alpha is 0 for water and 255 for land
    std::int16_t normalX = 0;            // The unit normal as snorm16; y follows from them and is positive.
    std::int16_t normalZ = 0;
};
static_assert(sizeof(FarTerrainVertex) == 20);

struct FarTerrainMesh {
    std::vector<FarTerrainVertex> vertices;
    std::vector<std::uint32_t> indices;
    float minY = 0.0f;  // Heights of the lowest and highest vertex.
    float maxY = 0.0f;
};

// The tile that covers world blocks [tileX * 64, tileX * 64 + 64) by the same in z.
FarTerrainMesh buildFarTerrainTile(const OverworldConfig& config, const FarPalette& palette, int tileX, int tileZ);

}  // namespace Engine::Voxel
