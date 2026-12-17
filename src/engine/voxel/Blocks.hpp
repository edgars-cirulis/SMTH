#pragma once

#include "VoxelTypes.hpp"

#include <array>
#include <string_view>

namespace Engine::Voxel {

// Tiles of the 5x4 voxel texture atlas, row by row.
enum class BlockTile : std::uint8_t {
    GrassTop,
    GrassSide,
    Dirt,
    Stone,
    Sand,
    WoodSide,
    WoodEnd,
    Leaves,
    Brick,
    Moss,
    Water,
    Snow,
    Clay,
    AutumnLeaves,
    PineLeaves,
    DarkStone,
    BirchBark,
    PineBark,
    Cobblestone,
    Granite,
};

// Keep in sync with shaders/shared.glsl and tools/generate_voxel_textures.py.
// Every tile sits in a larger cell with edge-extruded gutters for mip filtering.
inline constexpr std::uint32_t kAtlasColumns = 5;
inline constexpr std::uint32_t kAtlasRows = 4;
inline constexpr std::uint32_t kAtlasTileSize = 32;
inline constexpr std::uint32_t kAtlasGutter = 16;
inline constexpr std::uint32_t kAtlasCellSize = kAtlasTileSize + 2 * kAtlasGutter;
inline constexpr std::uint32_t kAtlasWidth = kAtlasColumns * kAtlasCellSize;
inline constexpr std::uint32_t kAtlasHeight = kAtlasRows * kAtlasCellSize;

// Tiles with alpha holes. Both fragment shaders discard those texels.
inline constexpr std::array<std::uint32_t, 3> kCutoutTiles{
    static_cast<std::uint32_t>(BlockTile::Leaves),
    static_cast<std::uint32_t>(BlockTile::AutumnLeaves),
    static_cast<std::uint32_t>(BlockTile::PineLeaves),
};

namespace Blocks {
inline constexpr BlockId Grass = 1;
inline constexpr BlockId Dirt = 2;
inline constexpr BlockId Stone = 3;
inline constexpr BlockId Sand = 4;
inline constexpr BlockId Wood = 5;
inline constexpr BlockId Leaves = 6;
inline constexpr BlockId Brick = 7;
inline constexpr BlockId Moss = 8;
inline constexpr BlockId Water = 9;
inline constexpr BlockId Snow = 10;
inline constexpr BlockId Clay = 11;
inline constexpr BlockId PineLeaves = 12;
inline constexpr BlockId AutumnLeaves = 13;
inline constexpr BlockId BirchWood = 14;
inline constexpr BlockId PineWood = 15;
inline constexpr BlockId Cobblestone = 16;
inline constexpr BlockId Granite = 17;
}  // namespace Blocks

struct BlockDefinition {
    std::string_view name;
    bool solid = true;          // Collides with the player.
    bool occludesFaces = true;  // Hides the faces of neighbouring blocks.
    BlockTile top{};
    BlockTile side{};
    BlockTile bottom{};

    constexpr bool castsAmbientOcclusion() const { return solid && occludesFaces; }
};

namespace detail {
constexpr BlockDefinition cube(std::string_view name, BlockTile tile)
{
    return { name, true, true, tile, tile, tile };
}
constexpr BlockDefinition foliage(std::string_view name, BlockTile tile)
{
    return { name, true, false, tile, tile, tile };
}
constexpr BlockDefinition log(std::string_view name, BlockTile bark)
{
    return { name, true, true, BlockTile::WoodEnd, bark, BlockTile::WoodEnd };
}

// Indexed by block ID.
inline constexpr std::array kBlockTable{
    BlockDefinition{ "air", false, false },
    BlockDefinition{ "grass", true, true, BlockTile::GrassTop, BlockTile::GrassSide, BlockTile::Dirt },
    cube("dirt", BlockTile::Dirt),
    BlockDefinition{ "stone", true, true, BlockTile::Stone, BlockTile::Stone, BlockTile::DarkStone },
    cube("sand", BlockTile::Sand),
    log("wood", BlockTile::WoodSide),
    foliage("leaves", BlockTile::Leaves),
    cube("brick", BlockTile::Brick),
    cube("moss", BlockTile::Moss),
    BlockDefinition{ "water", false, false, BlockTile::Water, BlockTile::Water, BlockTile::Water },
    cube("snow", BlockTile::Snow),
    cube("clay", BlockTile::Clay),
    foliage("pine_leaves", BlockTile::PineLeaves),
    foliage("autumn_leaves", BlockTile::AutumnLeaves),
    log("birch_wood", BlockTile::BirchBark),
    log("pine_wood", BlockTile::PineBark),
    cube("cobblestone", BlockTile::Cobblestone),
    cube("granite", BlockTile::Granite),
};
static_assert(kBlockTable.size() == Blocks::Granite + 1);
}  // namespace detail

constexpr bool isRegisteredBlock(BlockId id)
{
    return id < detail::kBlockTable.size();
}

// Unknown IDs behave like air.
constexpr const BlockDefinition& blockDefinition(BlockId id)
{
    return detail::kBlockTable[isRegisteredBlock(id) ? id : Air];
}

}  // namespace Engine::Voxel
