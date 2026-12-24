#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/voxel/GreedyMesher.hpp"
#include "engine/voxel/Materials.hpp"
#include "engine/voxel/PackedVertex.hpp"

#include <array>
#include <cassert>
#include <cmath>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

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
    static_assert(kMaterials.size() == kBlockTileCount && kBlockTileCount == 216);
    for (std::uint32_t tile = 0; tile < kBlockTileCount; ++tile) {
        const MaterialDef& def = kMaterials[tile];
        assert(colorInRange(def.base0) && colorInRange(def.base1) && colorInRange(def.accent) && colorInRange(def.detail));
        assert(channelInRange(def.roughness) && channelInRange(def.metallic));
        assert(channelInRange(def.featureRoughness) && channelInRange(def.featureMetallic));
        assert(def.emissive >= 0.0f && def.emissive <= 3.0f);
        assert(def.bevel >= 0.0f && def.bevel <= 1.5f);
        assert(def.variation >= 0.0f && def.variation <= 1.0f);
        assert(static_cast<std::uint32_t>(def.pattern) < kMaterialPatternCount);
        assert(def.cells == kMaterialCells);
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
    for (std::size_t index = kFirstAvatarTile; index <= kLastAvatarTile; ++index)
        assert(!used[index] && kMaterials[index].pattern == MaterialPattern::Avatar);
    for (std::size_t index = kLastAvatarTile + 1; index < used.size(); ++index)
        assert(used[index] && kMaterials[index].pattern != MaterialPattern::Avatar);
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
        assert(((top.flags & kMaterialCutout) != 0 && !block.plant) == (leafy || block.cutout));
        if (leafy)
            assert(!block.occludesFaces);
    }
    assert(material(BlockTile::Lava).pattern == MaterialPattern::Lava);
    assert(blockDefinition(Blocks::AetherCrystalOre).lightEmission == 7);
    assert(blockDefinition(Blocks::SnowyGrass).top == BlockTile::SnowyGrass);
    assert(kCreativeBlocks.size() == 309);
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
    for (std::uint32_t tile = 0; tile < kBlockTileCount; ++tile) {
        if (tile >= kFirstPlantTile && tile <= kLastAvatarTile)
            continue;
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

std::uint32_t shaderConstant(const std::string& source, const std::string& name)
{
    const std::string key = "const uint " + name + " = ";
    const std::size_t at = source.find(key);
    assert(at != std::string::npos);
    return static_cast<std::uint32_t>(std::stoul(source.substr(at + key.size())));
}

std::string shaderSource(const char* name)
{
    std::ifstream file(std::string(ARKVION_SHADER_DIR) + "/" + name);
    assert(file.good());
    std::stringstream buffer;
    buffer << file.rdbuf();
    return buffer.str();
}

void shaderConstantsMatchTheTables()
{
    const std::string materials = shaderSource("material_records.glsl");
    assert(shaderConstant(materials, "MATERIAL_COUNT") == kBlockTileCount);
    const std::array<const char*, kMaterialPatternCount> patterns{
        "PATTERN_SPECKLE", "PATTERN_BRICK",  "PATTERN_PLANKS", "PATTERN_LOG_SIDE", "PATTERN_BIRCH", "PATTERN_LOG_END", "PATTERN_GRASS_SIDE",
        "PATTERN_STRATA",  "PATTERN_ORE",    "PATTERN_COBBLE", "PATTERN_LEAVES",   "PATTERN_LAVA",  "PATTERN_PLANT",   "PATTERN_AVATAR",
        "PATTERN_GLASS",   "PATTERN_LADDER", "PATTERN_TORCH",  "PATTERN_DOOR",     "PATTERN_FRAME", "PATTERN_BOOKS",   "PATTERN_LANTERN",
        "PATTERN_CHEST",   "PATTERN_PANEL",  "PATTERN_WEAVE",  "PATTERN_TURF",
    };
    for (std::uint32_t i = 0; i < patterns.size(); ++i)
        assert(shaderConstant(materials, patterns[i]) == i);
    assert(static_cast<std::uint32_t>(MaterialPattern::Leaves) == 10 && static_cast<std::uint32_t>(MaterialPattern::Glass) == 14);
    assert(static_cast<std::uint32_t>(MaterialPattern::Turf) + 1 == kMaterialPatternCount);
    const auto styleConstant = [&](const char* name) {
        const std::string key = std::string("const int ") + name + " = ";
        const std::size_t at = materials.find(key);
        assert(at != std::string::npos);
        return std::stoi(materials.substr(at + key.size()));
    };
    assert(styleConstant("PANEL_PLATE") == static_cast<int>(PanelStyle::Plate));
    assert(styleConstant("PANEL_CUT") == static_cast<int>(PanelStyle::Cut));
    assert(styleConstant("WEAVE_KNIT") == static_cast<int>(WeaveStyle::Knit));
    assert(styleConstant("BRICK_TILES") == static_cast<int>(BrickStyle::Tiles));
    assert(styleConstant("BRICK_SHINGLES") == static_cast<int>(BrickStyle::Shingles));
    assert(shaderConstant(materials, "MATERIAL_CUTOUT") == kMaterialCutout);
    assert(shaderConstant(materials, "MATERIAL_BIOME_TINT") == kMaterialBiomeTint);
    assert(shaderConstant(materials, "MATERIAL_GLOWS") == kMaterialGlowsEverywhere);
    assert(shaderConstant(materials, "MATERIAL_PATCHY") == kMaterialPatchy);

    const std::string plants = shaderSource("plant_tile.glsl");
    assert(shaderConstant(plants, "FIRST_PLANT_TILE") == kFirstPlantTile);
    assert(shaderConstant(plants, "LAST_PLANT_TILE") == kLastPlantTile);
    assert(shaderConstant(plants, "SUGAR_CANE_TILE") == static_cast<std::uint32_t>(BlockTile::SugarCane));
}

void solidFacesNeverNeedCutouts()
{
    const auto needsCutout = [](std::uint32_t tile) {
        const MaterialDef& material = kMaterials[tile];
        switch (material.pattern) {
            case MaterialPattern::Leaves:
            case MaterialPattern::Plant:
            case MaterialPattern::Glass:
            case MaterialPattern::Ladder:
            case MaterialPattern::Avatar:
                return true;
            default:
                return (material.flags & kMaterialCutout) != 0;
        }
    };
    std::size_t solid = 0;
    std::size_t cutout = 0;
    for (std::size_t id = 1; id < detail::kBlockCount; ++id) {
        for (const BlockId neighbour : { Air, Blocks::Stone }) {
            VoxelWorld world;
            world.setBlock(8, 8, 8, static_cast<BlockId>(id));
            world.setBlock(9, 8, 8, neighbour);
            world.setBlock(8, 8, 9, static_cast<BlockId>(id));
            const VoxelMeshData mesh = GreedyMesher::build(world, { 0, 0, 0 });
            for (int group = 0; group < kFaceGroups; ++group) {
                for (std::uint32_t i = mesh.groupStart[static_cast<std::size_t>(group)];
                     i < mesh.groupStart[static_cast<std::size_t>(group) + 1]; ++i) {
                    const bool isSolid = (kSolidGroups & (1u << group)) != 0;
                    assert(!isSolid || !needsCutout(mesh.vertices[mesh.indices[i]].textureTile));
                    ++(isSolid ? solid : cutout);
                }
            }
        }
    }
    assert(solid > 0 && cutout > 0);
}

int main()
{
    shaderConstantsMatchTheTables();
    solidFacesNeverNeedCutouts();
    everyTileHasAValidMaterial();
    blocksOnlyUseExistingMaterials();
    materialsMatchWhatTheBlocksDo();
    plantSpritesAreUsable();
    iconsStayInColourRange();
    std::cout << "Validated " << kBlockTileCount << " materials and " << kPlantTileCount << " plant sprites.\n";
}
