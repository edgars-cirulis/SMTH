#pragma once

#include "VoxelTypes.hpp"

#include <array>
#include <string_view>

namespace Engine::Voxel {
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
    Glowstone,
    Bedrock,
    Gravel,
    Sandstone,
    RedSand,
    Terracotta,
    TerracottaOrange,
    TerracottaYellow,
    TerracottaWhite,
    TerracottaRed,
    TerracottaBrown,
    Ice,
    PackedIce,
    PodzolTop,
    PodzolSide,
    Mud,
    CactusSide,
    CactusTop,
    Lava,
    CherryLeaves,
    CherryBark,
    Diorite,
    Andesite,
    Tuff,
    DryGrassTop,
    DryGrassSide,
    CoalOre,
    IronOre,
    CopperOre,
    GoldOre,
    DiamondOre,
    LapisOre,
    RedstoneOre,
    DeepCoalOre,
    DeepIronOre,
    DeepCopperOre,
    DeepGoldOre,
    DeepDiamondOre,
    DeepLapisOre,
    DeepRedstoneOre,
    DarkOakLeaves,
    DarkOakBark,
    Calcite,
    Deepslate,
    CoarseDirt,
    OakPlanks,
    DarkOakPlanks,
    SnowyGrass,
    AetherCrystalOre,
    ShortGrass,
    TallGrass,
    Fern,
    Dandelion,
    Poppy,
    Cornflower,
    OxeyeDaisy,
    Allium,
    PinkTulip,
    DeadBush,
    RedMushroom,
    BrownMushroom,
    SugarCane,
    Bush,
    Heather,
};

inline constexpr std::uint32_t kAtlasColumns = 8;
inline constexpr std::uint32_t kAtlasRows = 11;
inline constexpr std::uint32_t kAtlasTileSize = 64;
inline constexpr std::uint32_t kAtlasGutter = 16;
inline constexpr std::uint32_t kAtlasCellSize = kAtlasTileSize + 2 * kAtlasGutter;
inline constexpr std::uint32_t kAtlasWidth = kAtlasColumns * kAtlasCellSize;
inline constexpr std::uint32_t kAtlasHeight = kAtlasRows * kAtlasCellSize;

inline constexpr std::uint32_t kFirstPlantTile = static_cast<std::uint32_t>(BlockTile::ShortGrass);
inline constexpr std::uint32_t kLastPlantTile = static_cast<std::uint32_t>(BlockTile::Heather);
static_assert(kFirstPlantTile == 69 && kLastPlantTile == 83 && static_cast<std::uint32_t>(BlockTile::SugarCane) == 81);

inline constexpr std::array<std::uint32_t, 5 + (kLastPlantTile - kFirstPlantTile + 1)> kCutoutTiles = [] {
    std::array<std::uint32_t, 5 + (kLastPlantTile - kFirstPlantTile + 1)> tiles{
        static_cast<std::uint32_t>(BlockTile::Leaves),        static_cast<std::uint32_t>(BlockTile::AutumnLeaves),
        static_cast<std::uint32_t>(BlockTile::PineLeaves),    static_cast<std::uint32_t>(BlockTile::CherryLeaves),
        static_cast<std::uint32_t>(BlockTile::DarkOakLeaves),
    };
    for (std::uint32_t tile = kFirstPlantTile; tile <= kLastPlantTile; ++tile)
        tiles[5 + tile - kFirstPlantTile] = tile;
    return tiles;
}();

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
inline constexpr BlockId Glowstone = 18;
inline constexpr BlockId Bedrock = 19;
inline constexpr BlockId Deepslate = 20;
inline constexpr BlockId Gravel = 21;
inline constexpr BlockId Sandstone = 22;
inline constexpr BlockId RedSand = 23;
inline constexpr BlockId Terracotta = 24;
inline constexpr BlockId TerracottaOrange = 25;
inline constexpr BlockId TerracottaYellow = 26;
inline constexpr BlockId TerracottaWhite = 27;
inline constexpr BlockId TerracottaRed = 28;
inline constexpr BlockId TerracottaBrown = 29;
inline constexpr BlockId Ice = 30;
inline constexpr BlockId PackedIce = 31;
inline constexpr BlockId Podzol = 32;
inline constexpr BlockId Mud = 33;
inline constexpr BlockId Cactus = 34;
inline constexpr BlockId Lava = 35;
inline constexpr BlockId CherryLeaves = 36;
inline constexpr BlockId CherryLog = 37;
inline constexpr BlockId Diorite = 38;
inline constexpr BlockId Andesite = 39;
inline constexpr BlockId Tuff = 40;
inline constexpr BlockId DryGrass = 41;
inline constexpr BlockId CoalOre = 42;
inline constexpr BlockId IronOre = 43;
inline constexpr BlockId CopperOre = 44;
inline constexpr BlockId GoldOre = 45;
inline constexpr BlockId DiamondOre = 46;
inline constexpr BlockId LapisOre = 47;
inline constexpr BlockId RedstoneOre = 48;
inline constexpr BlockId DeepCoalOre = 49;
inline constexpr BlockId DeepIronOre = 50;
inline constexpr BlockId DeepCopperOre = 51;
inline constexpr BlockId DeepGoldOre = 52;
inline constexpr BlockId DeepDiamondOre = 53;
inline constexpr BlockId DeepLapisOre = 54;
inline constexpr BlockId DeepRedstoneOre = 55;
inline constexpr BlockId DarkOakLeaves = 56;
inline constexpr BlockId DarkOakLog = 57;
inline constexpr BlockId Calcite = 58;
inline constexpr BlockId FlowingWater1 = 59;
inline constexpr BlockId FlowingWater2 = 60;
inline constexpr BlockId FlowingWater3 = 61;
inline constexpr BlockId FlowingWater4 = 62;
inline constexpr BlockId FlowingWater5 = 63;
inline constexpr BlockId FlowingWater6 = 64;
inline constexpr BlockId FlowingWater7 = 65;
inline constexpr BlockId FallingWater = 66;
inline constexpr BlockId CoarseDirt = 67;
inline constexpr BlockId OakPlanks = 68;
inline constexpr BlockId DarkOakPlanks = 69;
inline constexpr BlockId SnowyGrass = 70;
inline constexpr BlockId AetherCrystalOre = 71;
inline constexpr BlockId ShortGrass = 72;
inline constexpr BlockId TallGrass = 73;
inline constexpr BlockId Fern = 74;
inline constexpr BlockId Dandelion = 75;
inline constexpr BlockId Poppy = 76;
inline constexpr BlockId Cornflower = 77;
inline constexpr BlockId OxeyeDaisy = 78;
inline constexpr BlockId Allium = 79;
inline constexpr BlockId PinkTulip = 80;
inline constexpr BlockId DeadBush = 81;
inline constexpr BlockId RedMushroom = 82;
inline constexpr BlockId BrownMushroom = 83;
inline constexpr BlockId SugarCane = 84;
inline constexpr BlockId Bush = 85;
inline constexpr BlockId Heather = 86;
inline constexpr BlockId FirstPlant = ShortGrass;
inline constexpr BlockId LastBlock = Heather;
}

constexpr bool isPlant(BlockId id) noexcept
{
    return id >= Blocks::FirstPlant && id <= Blocks::LastBlock;
}
constexpr bool isOpenCell(BlockId id) noexcept
{
    return id == Air || isPlant(id);
}

constexpr bool isWater(BlockId id) noexcept
{
    return id == Blocks::Water || (id >= Blocks::FlowingWater1 && id <= Blocks::FallingWater);
}
constexpr bool isWaterSource(BlockId id) noexcept
{
    return id == Blocks::Water;
}
constexpr int waterAmount(BlockId id) noexcept
{
    if (id == Blocks::Water || id == Blocks::FallingWater)
        return 8;
    return isWater(id) ? static_cast<int>(id - Blocks::FlowingWater1) + 1 : 0;
}
constexpr BlockId flowingWater(int amount, bool falling = false) noexcept
{
    if (falling)
        return Blocks::FallingWater;
    return static_cast<BlockId>(Blocks::FlowingWater1 + (amount < 1 ? 0 : (amount > 7 ? 6 : amount - 1)));
}

struct BlockDefinition {
    std::string_view name;
    bool solid = true;
    bool occludesFaces = true;
    BlockTile top{};
    BlockTile side{};
    BlockTile bottom{};
    std::uint8_t lightOpacity = 15;
    std::uint8_t lightEmission = 0;
    bool affectedByGravity = false;
    float friction = 0.6f;
    bool plant = false;

    constexpr bool castsAmbientOcclusion() const { return solid && occludesFaces; }
};

namespace detail {
constexpr BlockDefinition cube(std::string_view name, BlockTile tile)
{
    return { name, true, true, tile, tile, tile };
}
constexpr BlockDefinition foliage(std::string_view name, BlockTile tile)
{
    return { name, true, false, tile, tile, tile, 1 };
}
constexpr BlockDefinition emitter(std::string_view name, BlockTile tile, std::uint8_t emission)
{
    return { name, true, true, tile, tile, tile, 15, emission };
}
constexpr BlockDefinition looseCube(std::string_view name, BlockTile tile)
{
    return { name, true, true, tile, tile, tile, 15, 0, true };
}
constexpr BlockDefinition slippery(std::string_view name, BlockTile tile, float friction)
{
    return { name, true, true, tile, tile, tile, 15, 0, false, friction };
}
constexpr BlockDefinition flowingWaterBlock(std::string_view name)
{
    return { name, false, false, BlockTile::Water, BlockTile::Water, BlockTile::Water, 1 };
}
constexpr BlockDefinition plantBlock(std::string_view name, BlockTile tile)
{
    return { name, false, false, tile, tile, tile, 0, 0, false, 0.6f, true };
}
constexpr BlockDefinition log(std::string_view name, BlockTile bark)
{
    return { name, true, true, BlockTile::WoodEnd, bark, BlockTile::WoodEnd };
}

inline constexpr std::array kBlockTable{
    BlockDefinition{ "air", false, false, {}, {}, {}, 0 },
    BlockDefinition{ "grass", true, true, BlockTile::GrassTop, BlockTile::GrassSide, BlockTile::Dirt },
    cube("dirt", BlockTile::Dirt),
    cube("stone", BlockTile::Stone),
    looseCube("sand", BlockTile::Sand),
    log("wood", BlockTile::WoodSide),
    foliage("leaves", BlockTile::Leaves),
    cube("brick", BlockTile::Brick),
    cube("moss", BlockTile::Moss),
    BlockDefinition{ "water", false, false, BlockTile::Water, BlockTile::Water, BlockTile::Water, 1 },
    cube("snow", BlockTile::Snow),
    cube("clay", BlockTile::Clay),
    foliage("pine_leaves", BlockTile::PineLeaves),
    foliage("autumn_leaves", BlockTile::AutumnLeaves),
    log("birch_wood", BlockTile::BirchBark),
    log("pine_wood", BlockTile::PineBark),
    cube("cobblestone", BlockTile::Cobblestone),
    cube("granite", BlockTile::Granite),
    emitter("glowstone", BlockTile::Glowstone, 15),
    cube("bedrock", BlockTile::Bedrock),
    cube("deepslate", BlockTile::Deepslate),
    looseCube("gravel", BlockTile::Gravel),
    cube("sandstone", BlockTile::Sandstone),
    looseCube("red_sand", BlockTile::RedSand),
    cube("terracotta", BlockTile::Terracotta),
    cube("orange_terracotta", BlockTile::TerracottaOrange),
    cube("yellow_terracotta", BlockTile::TerracottaYellow),
    cube("white_terracotta", BlockTile::TerracottaWhite),
    cube("red_terracotta", BlockTile::TerracottaRed),
    cube("brown_terracotta", BlockTile::TerracottaBrown),
    BlockDefinition{ "ice", true, true, BlockTile::Ice, BlockTile::Ice, BlockTile::Ice, 2, 0, false, 0.98f },
    slippery("packed_ice", BlockTile::PackedIce, 0.98f),
    BlockDefinition{ "podzol", true, true, BlockTile::PodzolTop, BlockTile::PodzolSide, BlockTile::Dirt },
    cube("mud", BlockTile::Mud),
    BlockDefinition{ "cactus", true, true, BlockTile::CactusTop, BlockTile::CactusSide, BlockTile::CactusTop },
    emitter("lava", BlockTile::Lava, 15),
    foliage("cherry_leaves", BlockTile::CherryLeaves),
    log("cherry_log", BlockTile::CherryBark),
    cube("diorite", BlockTile::Diorite),
    cube("andesite", BlockTile::Andesite),
    cube("tuff", BlockTile::Tuff),
    BlockDefinition{ "dry_grass", true, true, BlockTile::DryGrassTop, BlockTile::DryGrassSide, BlockTile::Dirt },
    cube("coal_ore", BlockTile::CoalOre),
    cube("iron_ore", BlockTile::IronOre),
    cube("copper_ore", BlockTile::CopperOre),
    cube("gold_ore", BlockTile::GoldOre),
    cube("diamond_ore", BlockTile::DiamondOre),
    cube("lapis_ore", BlockTile::LapisOre),
    cube("redstone_ore", BlockTile::RedstoneOre),
    cube("deepslate_coal_ore", BlockTile::DeepCoalOre),
    cube("deepslate_iron_ore", BlockTile::DeepIronOre),
    cube("deepslate_copper_ore", BlockTile::DeepCopperOre),
    cube("deepslate_gold_ore", BlockTile::DeepGoldOre),
    cube("deepslate_diamond_ore", BlockTile::DeepDiamondOre),
    cube("deepslate_lapis_ore", BlockTile::DeepLapisOre),
    cube("deepslate_redstone_ore", BlockTile::DeepRedstoneOre),
    foliage("dark_oak_leaves", BlockTile::DarkOakLeaves),
    log("dark_oak_log", BlockTile::DarkOakBark),
    cube("calcite", BlockTile::Calcite),
    flowingWaterBlock("water_1"),
    flowingWaterBlock("water_2"),
    flowingWaterBlock("water_3"),
    flowingWaterBlock("water_4"),
    flowingWaterBlock("water_5"),
    flowingWaterBlock("water_6"),
    flowingWaterBlock("water_7"),
    flowingWaterBlock("falling_water"),
    cube("coarse_dirt", BlockTile::CoarseDirt),
    cube("oak_planks", BlockTile::OakPlanks),
    cube("dark_oak_planks", BlockTile::DarkOakPlanks),
    BlockDefinition{ "snowy_grass", true, true, BlockTile::SnowyGrass, BlockTile::SnowyGrass, BlockTile::Dirt },
    emitter("aether_crystal_ore", BlockTile::AetherCrystalOre, 7),
    plantBlock("short_grass", BlockTile::ShortGrass),
    plantBlock("tall_grass", BlockTile::TallGrass),
    plantBlock("fern", BlockTile::Fern),
    plantBlock("dandelion", BlockTile::Dandelion),
    plantBlock("poppy", BlockTile::Poppy),
    plantBlock("cornflower", BlockTile::Cornflower),
    plantBlock("oxeye_daisy", BlockTile::OxeyeDaisy),
    plantBlock("allium", BlockTile::Allium),
    plantBlock("pink_tulip", BlockTile::PinkTulip),
    plantBlock("dead_bush", BlockTile::DeadBush),
    plantBlock("red_mushroom", BlockTile::RedMushroom),
    plantBlock("brown_mushroom", BlockTile::BrownMushroom),
    plantBlock("sugar_cane", BlockTile::SugarCane),
    plantBlock("bush", BlockTile::Bush),
    plantBlock("heather", BlockTile::Heather),
};
static_assert(kBlockTable.size() == Blocks::LastBlock + 1);

constexpr bool blockTexturesFitAtlas()
{
    constexpr std::uint32_t tileCount = kAtlasColumns * kAtlasRows;
    for (const BlockDefinition& block : kBlockTable) {
        if (static_cast<std::uint32_t>(block.top) >= tileCount || static_cast<std::uint32_t>(block.side) >= tileCount ||
            static_cast<std::uint32_t>(block.bottom) >= tileCount)
            return false;
    }
    return true;
}
static_assert(blockTexturesFitAtlas(), "Every registered block face must reference a material in the runtime atlas.");
}

constexpr bool isRegisteredBlock(BlockId id)
{
    return id < detail::kBlockTable.size();
}

inline constexpr std::size_t kCreativeBlockCount = Blocks::Calcite + 5 + (Blocks::LastBlock - Blocks::FirstPlant + 1);
inline constexpr std::array<BlockId, kCreativeBlockCount> kCreativeBlocks = [] {
    std::array<BlockId, kCreativeBlockCount> blocks{};
    std::size_t index = 0;
    for (BlockId id = 1; id <= Blocks::Calcite; ++id)
        blocks[index++] = id;
    blocks[index++] = Blocks::CoarseDirt;
    blocks[index++] = Blocks::OakPlanks;
    blocks[index++] = Blocks::DarkOakPlanks;
    blocks[index++] = Blocks::SnowyGrass;
    blocks[index++] = Blocks::AetherCrystalOre;
    for (BlockId id = Blocks::FirstPlant; id <= Blocks::LastBlock; ++id)
        blocks[index++] = id;
    return blocks;
}();

constexpr const BlockDefinition& blockDefinition(BlockId id)
{
    return detail::kBlockTable[isRegisteredBlock(id) ? id : Air];
}

constexpr bool canSupportPlant(BlockId id)
{
    const BlockDefinition& definition = blockDefinition(id);
    return definition.solid && definition.occludesFaces;
}
}
