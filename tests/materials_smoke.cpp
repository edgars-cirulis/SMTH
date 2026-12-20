#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/voxel/Materials.hpp"
#include "engine/voxel/PackedVertex.hpp"

#include <array>
#include <cassert>
#include <cmath>
#include <iostream>

using namespace Engine::Voxel;

namespace {
bool channelInRange(float value)
{
    return value >= 0.0f && value <= 1.0f;
}

bool colorInRange(Rgb color)
{
    return channelInRange(color.r) && channelInRange(color.g) && channelInRange(color.b);
}

void everyTileHasAValidMaterial()
{
    static_assert(kMaterials.size() == kBlockTileCount && kBlockTileCount == 91);
    for (std::uint32_t tile = 0; tile < kBlockTileCount; ++tile) {
        const MaterialDef& def = kMaterials[tile];
        assert(colorInRange(def.base0) && colorInRange(def.base1) && colorInRange(def.accent) && colorInRange(def.detail));
        assert(channelInRange(def.roughness) && channelInRange(def.metallic));
        assert(channelInRange(def.featureRoughness) && channelInRange(def.featureMetallic));
        assert(def.emissive >= 0.0f && def.emissive <= 3.0f);
        assert(def.bevel >= 0.0f && def.bevel <= 1.5f);
        assert(def.variation >= 0.0f && def.variation <= 1.0f);
        assert(static_cast<std::uint32_t>(def.pattern) < kMaterialPatternCount);
        assert(def.cells == 4 || def.cells == 8 || def.cells == 16);
        assert(tile <= kPackedMaxTile);
    }
}

void blocksOnlyUseExistingMaterials()
{
    std::array<bool, kBlockTileCount> used{};
    for (BlockId id = 0; id <= Blocks::LastBlock; ++id) {
        assert(isRegisteredBlock(id));
        const BlockDefinition& block = blockDefinition(id);
        assert(!block.name.empty());
        for (BlockTile tile : { block.top, block.side, block.bottom }) {
            const auto index = static_cast<std::size_t>(tile);
            assert(index < kBlockTileCount);
            used[index] = true;
            VoxelVertex vertex;
            vertex.textureTile = static_cast<std::uint32_t>(index);
            assert(unpackVertex(packVertex(vertex)).textureTile == index);
        }
    }
    for (std::size_t index = 0; index < kFirstAvatarTile; ++index)
        assert(used[index] || index == static_cast<std::size_t>(BlockTile::DarkStone));
    for (std::size_t index = kFirstAvatarTile; index < used.size(); ++index)
        assert(!used[index] && kMaterials[index].pattern == MaterialPattern::Avatar);
}

void materialsMatchWhatTheBlocksDo()
{
    for (BlockId id = 1; id <= Blocks::LastBlock; ++id) {
        const BlockDefinition& block = blockDefinition(id);
        if (isWater(id))
            continue;
        const MaterialDef& top = material(block.top);
        assert((top.pattern == MaterialPattern::Plant) == block.plant);
        assert(block.plant == isPlant(id));
        if (block.lightEmission > 0) {
            const bool glows = (top.flags & kMaterialGlowsEverywhere) != 0 || top.emissive > 0.0f;
            assert(glows);
        }
        const bool leafy = top.pattern == MaterialPattern::Leaves;
        assert(leafy == ((top.flags & kMaterialCutout) != 0 && !block.plant));
        if (leafy)
            assert(!block.occludesFaces);
    }
    assert(material(BlockTile::Lava).pattern == MaterialPattern::Lava);
    assert(blockDefinition(Blocks::AetherCrystalOre).lightEmission == 7);
    assert(blockDefinition(Blocks::SnowyGrass).top == BlockTile::SnowyGrass);
    assert(kCreativeBlocks.size() == 78);
}

void plantSpritesAreUsable()
{
    for (std::uint32_t tile = kFirstPlantTile; tile <= kLastPlantTile; ++tile) {
        const BlockTile plantTile = static_cast<BlockTile>(tile);
        const PlantSprite& sprite = plantSprite(plantTile);
        const int covered = sprite.covered();
        assert(covered >= 24 && covered <= kSpritePixels * 3 / 4);
        bool touchesGround = false;
        for (int x = 0; x < kSpriteSize; ++x)
            touchesGround |= sprite.at(x, 0) != 0;
        assert(touchesGround);
        for (std::uint8_t pixel : sprite.pixels)
            assert(pixel <= 4);
        assert(std::abs(spriteCoverage(plantTile) - static_cast<float>(covered) / kSpritePixels) < 1e-6f);
        assert(material(plantTile).pattern == MaterialPattern::Plant);
    }
}

void iconsStayInColourRange()
{
    for (std::uint32_t tile = 0; tile < kFirstPlantTile; ++tile) {
        for (bool top : { false, true }) {
            for (int y = 0; y < 4; ++y) {
                for (int x = 0; x < 4; ++x) {
                    const Rgb color = iconCell(static_cast<BlockTile>(tile), top, x, y, 4);
                    assert(color.r >= 0.0f && color.g >= 0.0f && color.b >= 0.0f);
                    assert(color.r <= 1.6f && color.g <= 1.6f && color.b <= 1.6f);
                }
            }
        }
    }
    const Rgb strip = iconCell(BlockTile::GrassSide, false, 0, 0, 4);
    const Rgb dirt = iconCell(BlockTile::GrassSide, false, 0, 3, 4);
    assert(strip.g > strip.r && dirt.r > dirt.g);
}
}

int main()
{
    everyTileHasAValidMaterial();
    blocksOnlyUseExistingMaterials();
    materialsMatchWhatTheBlocksDo();
    plantSpritesAreUsable();
    iconsStayInColourRange();
    std::cout << "Validated " << kBlockTileCount << " materials and " << kPlantTileCount << " plant sprites.\n";
}
