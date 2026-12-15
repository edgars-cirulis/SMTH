#pragma once

#include "VoxelTypes.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace Engine::Voxel {

enum class RenderLayer : std::uint8_t { Opaque, Cutout, Transparent };

// 4x4 voxel atlas tile indices. A greedy quad repeats the selected tile in
// block units, so merged faces retain the same texel density as single blocks.
enum class BlockTextureTile : std::uint8_t {
    GrassTop = 0,
    GrassSide = 1,
    Dirt = 2,
    Stone = 3,
    Sand = 4,
    WoodSide = 5,
    WoodEnd = 6,
    Leaves = 7,
    Brick = 8,
    Moss = 9,
    Water = 10,
    Snow = 11,
    Clay = 12,
    AutumnLeaves = 13,
    PineLeaves = 14,
    DarkStone = 15
};

struct BlockDefinition {
    BlockId id = Air;
    std::string name = "air";
    Float4 color{ 0.0f, 0.0f, 0.0f, 0.0f };
    RenderLayer renderLayer = RenderLayer::Opaque;
    bool solid = false;
    bool occludesFaces = false;
    bool castsAmbientOcclusion = false;
    std::uint8_t topTexture = 0;
    std::uint8_t sideTexture = 0;
    std::uint8_t bottomTexture = 0;
};

class BlockRegistry {
   public:
    BlockRegistry();

    bool registerBlock(BlockDefinition definition, std::string* error = nullptr);
    const BlockDefinition& get(BlockId id) const noexcept;
    BlockId find(std::string_view name) const noexcept;
    std::size_t size() const noexcept { return definitions.size(); }

    static BlockRegistry makeDefault();

    static constexpr BlockId Grass = 1;
    static constexpr BlockId Dirt = 2;
    static constexpr BlockId Stone = 3;
    static constexpr BlockId Sand = 4;
    static constexpr BlockId Wood = 5;
    static constexpr BlockId Leaves = 6;
    static constexpr BlockId Brick = 7;
    static constexpr BlockId Moss = 8;
    static constexpr BlockId Water = 9;
    static constexpr BlockId Snow = 10;
    static constexpr BlockId Clay = 11;
    static constexpr BlockId PineLeaves = 12;
    static constexpr BlockId AutumnLeaves = 13;

   private:
    std::vector<BlockDefinition> definitions;
};

}  // namespace Engine::Voxel
