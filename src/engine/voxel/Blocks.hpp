#pragma once

#include "BlockShape.hpp"
#include "BlockTiles.hpp"
#include "VoxelTypes.hpp"

#include <array>
#include <cstddef>
#include <string_view>

namespace Engine::Voxel {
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
inline constexpr BlockId LastPlant = Heather;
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

inline constexpr std::uint8_t kOpaqueLight = 15;
inline constexpr std::uint8_t kPartialLight = 16;

struct BlockDefinition {
    std::string_view name;
    bool solid = true;
    bool occludesFaces = true;
    BlockTile top{};
    BlockTile side{};
    BlockTile bottom{};
    std::uint8_t lightOpacity = kOpaqueLight;
    std::uint8_t lightEmission = 0;
    bool affectedByGravity = false;
    float friction = 0.6f;
    bool plant = false;
    BlockShape shape = BlockShape::Cube;
    std::uint8_t state = 0;
    BlockId item = 0;
    BlockId full = 0;
    BlockCategory category = BlockCategory::Hidden;
    bool cutout = false;
    BlockTile front{};
    bool faced = false;

    constexpr bool castsAmbientOcclusion() const { return solid && occludesFaces; }
    constexpr bool isShaped() const { return shape != BlockShape::Cube && shape != BlockShape::Plant; }
    constexpr bool blocksLight() const { return lightOpacity == kOpaqueLight; }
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
    return { name, false, false, tile, tile, tile, 0, 0, false, 0.6f, true, BlockShape::Plant };
}
constexpr BlockDefinition log(std::string_view name, BlockTile end, BlockTile bark)
{
    return { name, true, true, end, bark, end };
}

inline constexpr std::array<BlockDefinition, Blocks::LastPlant + 1> kLegacyBlocks{
    BlockDefinition{ "air", false, false, {}, {}, {}, 0 },
    BlockDefinition{ "grass", true, true, BlockTile::GrassTop, BlockTile::GrassSide, BlockTile::Dirt },
    cube("dirt", BlockTile::Dirt),
    cube("stone", BlockTile::Stone),
    looseCube("sand", BlockTile::Sand),
    log("wood", BlockTile::WoodEnd, BlockTile::WoodSide),
    foliage("leaves", BlockTile::Leaves),
    cube("brick", BlockTile::Brick),
    cube("moss", BlockTile::Moss),
    BlockDefinition{ "water", false, false, BlockTile::Water, BlockTile::Water, BlockTile::Water, 1 },
    cube("snow", BlockTile::Snow),
    cube("clay", BlockTile::Clay),
    foliage("pine_leaves", BlockTile::PineLeaves),
    foliage("autumn_leaves", BlockTile::AutumnLeaves),
    log("birch_wood", BlockTile::BirchEnd, BlockTile::BirchBark),
    log("pine_wood", BlockTile::PineEnd, BlockTile::PineBark),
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
    log("cherry_log", BlockTile::CherryEnd, BlockTile::CherryBark),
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
    log("dark_oak_log", BlockTile::DarkOakEnd, BlockTile::DarkOakBark),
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

constexpr BlockCategory legacyCategory(BlockId id)
{
    if (id == Air || (id >= Blocks::FlowingWater1 && id <= Blocks::FallingWater))
        return BlockCategory::Hidden;
    if (id >= Blocks::FirstPlant && id <= Blocks::LastPlant)
        return BlockCategory::Plants;
    switch (id) {
        case Blocks::Wood:
        case Blocks::BirchWood:
        case Blocks::PineWood:
        case Blocks::CherryLog:
        case Blocks::DarkOakLog:
        case Blocks::OakPlanks:
        case Blocks::DarkOakPlanks:
            return BlockCategory::Wood;
        case Blocks::Grass:
        case Blocks::Dirt:
        case Blocks::Sand:
        case Blocks::Leaves:
        case Blocks::Moss:
        case Blocks::Water:
        case Blocks::Snow:
        case Blocks::Clay:
        case Blocks::PineLeaves:
        case Blocks::AutumnLeaves:
        case Blocks::Gravel:
        case Blocks::RedSand:
        case Blocks::Ice:
        case Blocks::PackedIce:
        case Blocks::Podzol:
        case Blocks::Mud:
        case Blocks::Cactus:
        case Blocks::Lava:
        case Blocks::CherryLeaves:
        case Blocks::DryGrass:
        case Blocks::DarkOakLeaves:
        case Blocks::CoarseDirt:
        case Blocks::SnowyGrass:
            return BlockCategory::Natural;
        case Blocks::Terracotta:
        case Blocks::TerracottaOrange:
        case Blocks::TerracottaYellow:
        case Blocks::TerracottaWhite:
        case Blocks::TerracottaRed:
        case Blocks::TerracottaBrown:
            return BlockCategory::Colored;
        case Blocks::Glowstone:
            return BlockCategory::Utility;
        default:
            return BlockCategory::Stone;
    }
}

struct CubeSpec {
    std::string_view name;
    BlockTile top{};
    BlockTile side{};
    BlockTile bottom{};
    BlockCategory category = BlockCategory::Stone;
    std::uint8_t opacity = kOpaqueLight;
    std::uint8_t emission = 0;
    bool occludes = true;
    bool cutout = false;
};

constexpr CubeSpec plain(std::string_view name, BlockTile tile, BlockCategory category)
{
    return { name, tile, tile, tile, category };
}
constexpr CubeSpec logCube(std::string_view name, BlockTile end, BlockTile bark)
{
    return { name, end, bark, end, BlockCategory::Wood };
}

inline constexpr std::array<std::string_view, kColorCount> kConcreteNames{
    "white_concrete", "orange_concrete", "magenta_concrete",    "light_blue_concrete", "yellow_concrete", "lime_concrete",
    "pink_concrete",  "gray_concrete",   "light_gray_concrete", "cyan_concrete",       "purple_concrete", "blue_concrete",
    "brown_concrete", "green_concrete",  "red_concrete",        "black_concrete"
};
inline constexpr std::array<std::string_view, kColorCount> kWoolNames{ "white_wool",      "orange_wool", "magenta_wool", "light_blue_wool",
                                                                       "yellow_wool",     "lime_wool",   "pink_wool",    "gray_wool",
                                                                       "light_gray_wool", "cyan_wool",   "purple_wool",  "blue_wool",
                                                                       "brown_wool",      "green_wool",  "red_wool",     "black_wool" };
inline constexpr std::array<std::string_view, kColorCount> kPaintedNames{
    "painted_white_terracotta",      "painted_orange_terracotta", "painted_magenta_terracotta", "painted_light_blue_terracotta",
    "painted_yellow_terracotta",     "painted_lime_terracotta",   "painted_pink_terracotta",    "painted_gray_terracotta",
    "painted_light_gray_terracotta", "painted_cyan_terracotta",   "painted_purple_terracotta",  "painted_blue_terracotta",
    "painted_brown_terracotta",      "painted_green_terracotta",  "painted_red_terracotta",     "painted_black_terracotta"
};

inline constexpr std::array kBaseCubes{
    plain("birch_planks", BlockTile::BirchPlanks, BlockCategory::Wood),
    plain("spruce_planks", BlockTile::SprucePlanks, BlockCategory::Wood),
    plain("cherry_planks", BlockTile::CherryPlanks, BlockCategory::Wood),
    plain("jungle_planks", BlockTile::JunglePlanks, BlockCategory::Wood),
    plain("acacia_planks", BlockTile::AcaciaPlanks, BlockCategory::Wood),
    logCube("jungle_log", BlockTile::JungleEnd, BlockTile::JungleBark),
    logCube("acacia_log", BlockTile::AcaciaEnd, BlockTile::AcaciaBark),
    logCube("stripped_oak_log", BlockTile::WoodEnd, BlockTile::StrippedOak),
    logCube("stripped_birch_log", BlockTile::BirchEnd, BlockTile::StrippedBirch),
    logCube("stripped_spruce_log", BlockTile::PineEnd, BlockTile::StrippedSpruce),
    logCube("stripped_cherry_log", BlockTile::CherryEnd, BlockTile::StrippedCherry),
    logCube("stripped_dark_oak_log", BlockTile::DarkOakEnd, BlockTile::StrippedDarkOak),
    logCube("stripped_jungle_log", BlockTile::JungleEnd, BlockTile::StrippedJungle),
    logCube("stripped_acacia_log", BlockTile::AcaciaEnd, BlockTile::StrippedAcacia),
    plain("stone_bricks", BlockTile::StoneBricks, BlockCategory::Stone),
    plain("mossy_stone_bricks", BlockTile::MossyStoneBricks, BlockCategory::Stone),
    plain("cracked_stone_bricks", BlockTile::CrackedStoneBricks, BlockCategory::Stone),
    plain("chiseled_stone_bricks", BlockTile::ChiseledStoneBricks, BlockCategory::Stone),
    plain("smooth_stone", BlockTile::SmoothStone, BlockCategory::Stone),
    plain("polished_granite", BlockTile::PolishedGranite, BlockCategory::Stone),
    plain("polished_diorite", BlockTile::PolishedDiorite, BlockCategory::Stone),
    plain("polished_andesite", BlockTile::PolishedAndesite, BlockCategory::Stone),
    plain("mossy_cobblestone", BlockTile::MossyCobblestone, BlockCategory::Stone),
    plain("deepslate_bricks", BlockTile::DeepslateBricks, BlockCategory::Stone),
    plain("deepslate_tiles", BlockTile::DeepslateTiles, BlockCategory::Stone),
    plain("polished_deepslate", BlockTile::PolishedDeepslate, BlockCategory::Stone),
    plain("cobbled_deepslate", BlockTile::CobbledDeepslate, BlockCategory::Stone),
    plain("mud_bricks", BlockTile::MudBricks, BlockCategory::Stone),
    plain("cut_sandstone", BlockTile::CutSandstone, BlockCategory::Stone),
    plain("smooth_sandstone", BlockTile::SmoothSandstone, BlockCategory::Stone),
    plain("red_sandstone", BlockTile::RedSandstone, BlockCategory::Stone),
    plain("quartz_block", BlockTile::QuartzBlock, BlockCategory::Stone),
    plain("quartz_bricks", BlockTile::QuartzBricks, BlockCategory::Stone),
    plain("plaster", BlockTile::Plaster, BlockCategory::Stone),
    plain("timber_plaster", BlockTile::PlasterTimber, BlockCategory::Stone),
    plain("cross_timber_plaster", BlockTile::PlasterCross, BlockCategory::Stone),
    plain("slate_roof_tiles", BlockTile::RoofSlate, BlockCategory::Stone),
    plain("clay_roof_tiles", BlockTile::RoofClay, BlockCategory::Stone),
    plain("brown_roof_tiles", BlockTile::RoofBrown, BlockCategory::Stone),
    plain("iron_block", BlockTile::IronBlock, BlockCategory::Utility),
    plain("gold_block", BlockTile::GoldBlock, BlockCategory::Utility),
    plain("copper_block", BlockTile::CopperBlock, BlockCategory::Utility),
    plain("cut_copper", BlockTile::CutCopper, BlockCategory::Utility),
    plain("diamond_block", BlockTile::DiamondBlock, BlockCategory::Utility),
    plain("lapis_block", BlockTile::LapisBlock, BlockCategory::Utility),
    plain("coal_block", BlockTile::CoalBlock, BlockCategory::Utility),
    CubeSpec{ "bookshelf", BlockTile::OakPlanks, BlockTile::Bookshelf, BlockTile::OakPlanks, BlockCategory::Utility },
    CubeSpec{ "hay_bale", BlockTile::HayBaleTop, BlockTile::HayBaleSide, BlockTile::HayBaleTop, BlockCategory::Utility },
    CubeSpec{ "sea_lantern", BlockTile::SeaLantern, BlockTile::SeaLantern, BlockTile::SeaLantern, BlockCategory::Utility, kOpaqueLight,
              15 },
    CubeSpec{ "glass", BlockTile::Glass, BlockTile::Glass, BlockTile::Glass, BlockCategory::Utility, 0, 0, false, true },
};

inline constexpr std::size_t kCubeCount = kBaseCubes.size() + 3 * kColorCount;
inline constexpr std::array<CubeSpec, kCubeCount> kCubeSpecs = [] {
    std::array<CubeSpec, kCubeCount> specs{};
    std::size_t index = 0;
    for (const CubeSpec& spec : kBaseCubes)
        specs[index++] = spec;
    for (std::size_t color = 0; color < kColorCount; ++color) {
        const auto tile = static_cast<BlockTile>(static_cast<std::uint32_t>(BlockTile::ConcreteWhite) + color);
        specs[index++] = plain(kConcreteNames[color], tile, BlockCategory::Colored);
    }
    for (std::size_t color = 0; color < kColorCount; ++color) {
        const auto tile = static_cast<BlockTile>(static_cast<std::uint32_t>(BlockTile::WoolWhite) + color);
        specs[index++] = plain(kWoolNames[color], tile, BlockCategory::Colored);
    }
    for (std::size_t color = 0; color < kColorCount; ++color) {
        const auto tile = static_cast<BlockTile>(static_cast<std::uint32_t>(BlockTile::DyedWhite) + color);
        specs[index++] = plain(kPaintedNames[color], tile, BlockCategory::Colored);
    }
    return specs;
}();

inline constexpr BlockId kFirstCube = Blocks::LastPlant + 1;

constexpr BlockId idOfName(std::string_view name)
{
    for (std::size_t id = 1; id < kLegacyBlocks.size(); ++id)
        if (kLegacyBlocks[id].name == name)
            return static_cast<BlockId>(id);
    for (std::size_t i = 0; i < kCubeSpecs.size(); ++i)
        if (kCubeSpecs[i].name == name)
            return static_cast<BlockId>(kFirstCube + i);
    throw "unknown block name";
}

struct WoodSpec {
    std::string_view planks;
    std::string_view fence;
    std::string_view gate;
    std::string_view door;
    BlockTile lower;
    BlockTile upper;
    std::string_view trapdoor;
    std::string_view sign;
    std::string_view beam;
    BlockTile bark;
};

inline constexpr std::array kWoods{
    WoodSpec{ "oak_planks", "oak_fence", "oak_fence_gate", "oak_door", BlockTile::DoorOakLower, BlockTile::DoorOakUpper, "oak_trapdoor",
              "oak_sign", "oak_beam", BlockTile::WoodSide },
    WoodSpec{ "birch_planks", "birch_fence", "birch_fence_gate", "birch_door", BlockTile::DoorBirchLower, BlockTile::DoorBirchUpper,
              "birch_trapdoor", "birch_sign", "birch_beam", BlockTile::BirchBark },
    WoodSpec{ "spruce_planks", "spruce_fence", "spruce_fence_gate", "spruce_door", BlockTile::DoorSpruceLower, BlockTile::DoorSpruceUpper,
              "spruce_trapdoor", "spruce_sign", "spruce_beam", BlockTile::PineBark },
    WoodSpec{ "cherry_planks", "cherry_fence", "cherry_fence_gate", "cherry_door", BlockTile::DoorCherryLower, BlockTile::DoorCherryUpper,
              "cherry_trapdoor", "cherry_sign", "cherry_beam", BlockTile::CherryBark },
    WoodSpec{ "dark_oak_planks", "dark_oak_fence", "dark_oak_fence_gate", "dark_oak_door", BlockTile::DoorDarkOakLower,
              BlockTile::DoorDarkOakUpper, "dark_oak_trapdoor", "dark_oak_sign", "dark_oak_beam", BlockTile::DarkOakBark },
    WoodSpec{ "jungle_planks", "jungle_fence", "jungle_fence_gate", "jungle_door", BlockTile::DoorJungleLower, BlockTile::DoorJungleUpper,
              "jungle_trapdoor", "jungle_sign", "jungle_beam", BlockTile::JungleBark },
    WoodSpec{ "acacia_planks", "acacia_fence", "acacia_fence_gate", "acacia_door", BlockTile::DoorAcaciaLower, BlockTile::DoorAcaciaUpper,
              "acacia_trapdoor", "acacia_sign", "acacia_beam", BlockTile::AcaciaBark },
};

struct FamilySpec {
    std::string_view full;
    std::string_view slab;
    std::string_view stairs;
};

inline constexpr std::array kFamilies{
    FamilySpec{ "oak_planks", "oak_slab", "oak_stairs" },
    FamilySpec{ "birch_planks", "birch_slab", "birch_stairs" },
    FamilySpec{ "spruce_planks", "spruce_slab", "spruce_stairs" },
    FamilySpec{ "cherry_planks", "cherry_slab", "cherry_stairs" },
    FamilySpec{ "dark_oak_planks", "dark_oak_slab", "dark_oak_stairs" },
    FamilySpec{ "jungle_planks", "jungle_slab", "jungle_stairs" },
    FamilySpec{ "acacia_planks", "acacia_slab", "acacia_stairs" },
    FamilySpec{ "stone", "stone_slab", "stone_stairs" },
    FamilySpec{ "smooth_stone", "smooth_stone_slab", "smooth_stone_stairs" },
    FamilySpec{ "cobblestone", "cobblestone_slab", "cobblestone_stairs" },
    FamilySpec{ "mossy_cobblestone", "mossy_cobblestone_slab", "mossy_cobblestone_stairs" },
    FamilySpec{ "stone_bricks", "stone_brick_slab", "stone_brick_stairs" },
    FamilySpec{ "mossy_stone_bricks", "mossy_stone_brick_slab", "mossy_stone_brick_stairs" },
    FamilySpec{ "brick", "brick_slab", "brick_stairs" },
    FamilySpec{ "sandstone", "sandstone_slab", "sandstone_stairs" },
    FamilySpec{ "quartz_block", "quartz_slab", "quartz_stairs" },
    FamilySpec{ "deepslate_bricks", "deepslate_brick_slab", "deepslate_brick_stairs" },
    FamilySpec{ "polished_andesite", "polished_andesite_slab", "polished_andesite_stairs" },
    FamilySpec{ "mud_bricks", "mud_brick_slab", "mud_brick_stairs" },
    FamilySpec{ "terracotta", "terracotta_slab", "terracotta_stairs" },
    FamilySpec{ "plaster", "plaster_slab", "plaster_stairs" },
    FamilySpec{ "slate_roof_tiles", "slate_roof_slab", "slate_roof_stairs" },
    FamilySpec{ "clay_roof_tiles", "clay_roof_slab", "clay_roof_stairs" },
    FamilySpec{ "brown_roof_tiles", "brown_roof_slab", "brown_roof_stairs" },
};

struct WallSpec {
    std::string_view full;
    std::string_view name;
};

inline constexpr std::array kWalls{
    WallSpec{ "cobblestone", "cobblestone_wall" },  WallSpec{ "mossy_cobblestone", "mossy_cobblestone_wall" },
    WallSpec{ "stone_bricks", "stone_brick_wall" }, WallSpec{ "brick", "brick_wall" },
    WallSpec{ "sandstone", "sandstone_wall" },      WallSpec{ "deepslate_bricks", "deepslate_brick_wall" },
};

inline constexpr std::array<std::string_view, kColorCount> kCarpetNames{
    "white_carpet", "orange_carpet", "magenta_carpet",    "light_blue_carpet", "yellow_carpet", "lime_carpet",
    "pink_carpet",  "gray_carpet",   "light_gray_carpet", "cyan_carpet",       "purple_carpet", "blue_carpet",
    "brown_carpet", "green_carpet",  "red_carpet",        "black_carpet"
};
inline constexpr std::array<std::string_view, kColorCount> kBannerNames{
    "white_banner", "orange_banner", "magenta_banner",    "light_blue_banner", "yellow_banner", "lime_banner",
    "pink_banner",  "gray_banner",   "light_gray_banner", "cyan_banner",       "purple_banner", "blue_banner",
    "brown_banner", "green_banner",  "red_banner",        "black_banner"
};

inline constexpr std::size_t kSlabStates = 2;
inline constexpr std::size_t kStairStates = 8;
inline constexpr std::size_t kGateStates = 8;
inline constexpr std::size_t kDoorStates = 32;
inline constexpr std::size_t kLadderStates = 4;
inline constexpr std::size_t kTorchStates = 5;
inline constexpr std::size_t kTrapdoorStates = 16;
inline constexpr std::size_t kSignStates = 4;
inline constexpr std::size_t kBannerStates = 4;
inline constexpr std::size_t kBeamStates = 4;
inline constexpr std::size_t kLanternStates = 2;
inline constexpr std::size_t kFurnaceStates = 8;
inline constexpr std::size_t kBedStates = 8;
inline constexpr std::size_t kFarmlandStates = 2;
inline constexpr std::size_t kWheatStates = 3;

inline constexpr BlockId kFirstSlab = static_cast<BlockId>(kFirstCube + kCubeCount);
inline constexpr BlockId kFirstStairs = static_cast<BlockId>(kFirstSlab + kFamilies.size() * kSlabStates);
inline constexpr BlockId kFirstFence = static_cast<BlockId>(kFirstStairs + kFamilies.size() * kStairStates);
inline constexpr BlockId kFirstWall = static_cast<BlockId>(kFirstFence + kWoods.size());
inline constexpr BlockId kFirstGate = static_cast<BlockId>(kFirstWall + kWalls.size());
inline constexpr BlockId kGlassPane = static_cast<BlockId>(kFirstGate + kWoods.size() * kGateStates);
inline constexpr BlockId kFirstDoor = static_cast<BlockId>(kGlassPane + 1);
inline constexpr BlockId kFirstLadder = static_cast<BlockId>(kFirstDoor + kWoods.size() * kDoorStates);
inline constexpr BlockId kFirstTorch = static_cast<BlockId>(kFirstLadder + kLadderStates);
inline constexpr BlockId kFirstTrapdoor = static_cast<BlockId>(kFirstTorch + kTorchStates);
inline constexpr BlockId kFirstCarpet = static_cast<BlockId>(kFirstTrapdoor + kWoods.size() * kTrapdoorStates);
inline constexpr BlockId kFirstLantern = static_cast<BlockId>(kFirstCarpet + kColorCount);
inline constexpr BlockId kChest = static_cast<BlockId>(kFirstLantern + kLanternStates);
inline constexpr BlockId kFirstSign = static_cast<BlockId>(kChest + 1);
inline constexpr BlockId kFirstBanner = static_cast<BlockId>(kFirstSign + kWoods.size() * kSignStates);
inline constexpr BlockId kFirstBeam = static_cast<BlockId>(kFirstBanner + kColorCount * kBannerStates);
inline constexpr BlockId kCraftingTable = static_cast<BlockId>(kFirstBeam + kWoods.size() * kBeamStates);
inline constexpr BlockId kFirstFurnace = static_cast<BlockId>(kCraftingTable + 1);
inline constexpr BlockId kFirstBed = static_cast<BlockId>(kFirstFurnace + kFurnaceStates);
inline constexpr BlockId kFirstFarmland = static_cast<BlockId>(kFirstBed + kBedStates);
inline constexpr BlockId kFirstWheat = static_cast<BlockId>(kFirstFarmland + kFarmlandStates);
inline constexpr BlockId kSapling = static_cast<BlockId>(kFirstWheat + kWheatStates);
inline constexpr BlockId kWaystone = static_cast<BlockId>(kSapling + 1);
inline constexpr std::size_t kBlockCount = kWaystone + 1;

constexpr BlockDefinition shapedBlock(std::string_view name,
                                      BlockShape shape,
                                      std::uint8_t state,
                                      BlockTile top,
                                      BlockTile side,
                                      BlockTile bottom,
                                      std::uint8_t opacity,
                                      BlockCategory category)
{
    BlockDefinition def;
    def.name = name;
    def.solid = true;
    def.occludesFaces = false;
    def.top = top;
    def.side = side;
    def.bottom = bottom;
    def.lightOpacity = opacity;
    def.shape = shape;
    def.state = state;
    def.category = category;
    return def;
}

constexpr std::array<BlockDefinition, kBlockCount> buildBlockTable()
{
    std::array<BlockDefinition, kBlockCount> table{};
    for (std::size_t id = 0; id < kLegacyBlocks.size(); ++id) {
        table[id] = kLegacyBlocks[id];
        table[id].item = static_cast<BlockId>(id);
        table[id].category = legacyCategory(static_cast<BlockId>(id));
    }
    for (std::size_t i = 0; i < kCubeSpecs.size(); ++i) {
        const CubeSpec& spec = kCubeSpecs[i];
        BlockDefinition def;
        def.name = spec.name;
        def.occludesFaces = spec.occludes;
        def.top = spec.top;
        def.side = spec.side;
        def.bottom = spec.bottom;
        def.lightOpacity = spec.opacity;
        def.lightEmission = spec.emission;
        def.category = spec.category;
        def.cutout = spec.cutout;
        def.item = static_cast<BlockId>(kFirstCube + i);
        table[kFirstCube + i] = def;
    }
    for (std::size_t family = 0; family < kFamilies.size(); ++family) {
        const BlockId full = idOfName(kFamilies[family].full);
        const BlockDefinition& base = table[full];
        const auto slabBase = static_cast<BlockId>(kFirstSlab + family * kSlabStates);
        for (std::size_t half = 0; half < kSlabStates; ++half) {
            BlockDefinition def =
                shapedBlock(kFamilies[family].slab, BlockShape::Slab, static_cast<std::uint8_t>(half), base.top, base.side, base.bottom,
                            kPartialLight, half == 0 ? BlockCategory::Shaped : BlockCategory::Hidden);
            def.item = slabBase;
            def.full = full;
            table[slabBase + half] = def;
        }
        const auto stairBase = static_cast<BlockId>(kFirstStairs + family * kStairStates);
        for (std::size_t state = 0; state < kStairStates; ++state) {
            BlockDefinition def =
                shapedBlock(kFamilies[family].stairs, BlockShape::Stairs, static_cast<std::uint8_t>(state), base.top, base.side,
                            base.bottom, kPartialLight, state == 0 ? BlockCategory::Shaped : BlockCategory::Hidden);
            def.item = stairBase;
            def.full = full;
            table[stairBase + state] = def;
        }
    }
    for (std::size_t wood = 0; wood < kWoods.size(); ++wood) {
        const BlockDefinition& planks = table[idOfName(kWoods[wood].planks)];
        const auto fence = static_cast<BlockId>(kFirstFence + wood);
        BlockDefinition def =
            shapedBlock(kWoods[wood].fence, BlockShape::Fence, 0, planks.top, planks.side, planks.bottom, 0, BlockCategory::Shaped);
        def.item = fence;
        table[fence] = def;
        const auto gateBase = static_cast<BlockId>(kFirstGate + wood * kGateStates);
        for (std::size_t state = 0; state < kGateStates; ++state) {
            BlockDefinition gate = shapedBlock(kWoods[wood].gate, BlockShape::Gate, static_cast<std::uint8_t>(state), planks.top,
                                               planks.side, planks.bottom, 0, state == 0 ? BlockCategory::Shaped : BlockCategory::Hidden);
            gate.item = gateBase;
            table[gateBase + state] = gate;
        }
        const auto doorBase = static_cast<BlockId>(kFirstDoor + wood * kDoorStates);
        for (std::size_t state = 0; state < kDoorStates; ++state) {
            const bool upper = (state & 16u) != 0;
            const bool open = (state & 8u) != 0;
            const BlockTile tile = upper ? kWoods[wood].upper : kWoods[wood].lower;
            BlockDefinition door = shapedBlock(kWoods[wood].door, BlockShape::Door, static_cast<std::uint8_t>(state), tile, tile, tile,
                                               open ? 0 : kPartialLight, state == 0 ? BlockCategory::Shaped : BlockCategory::Hidden);
            door.item = doorBase;
            door.cutout = upper;
            table[doorBase + state] = door;
        }
    }
    for (std::size_t wall = 0; wall < kWalls.size(); ++wall) {
        const BlockDefinition& base = table[idOfName(kWalls[wall].full)];
        const auto id = static_cast<BlockId>(kFirstWall + wall);
        BlockDefinition def =
            shapedBlock(kWalls[wall].name, BlockShape::Wall, 0, base.top, base.side, base.bottom, 0, BlockCategory::Shaped);
        def.item = id;
        def.full = idOfName(kWalls[wall].full);
        table[id] = def;
    }
    {
        BlockDefinition def =
            shapedBlock("glass_pane", BlockShape::Pane, 0, BlockTile::Glass, BlockTile::Glass, BlockTile::Glass, 0, BlockCategory::Shaped);
        def.item = kGlassPane;
        def.cutout = true;
        table[kGlassPane] = def;
    }
    for (std::size_t state = 0; state < kLadderStates; ++state) {
        BlockDefinition def =
            shapedBlock("ladder", BlockShape::Ladder, static_cast<std::uint8_t>(state), BlockTile::Ladder, BlockTile::Ladder,
                        BlockTile::Ladder, 0, state == 0 ? BlockCategory::Utility : BlockCategory::Hidden);
        def.item = kFirstLadder;
        def.cutout = true;
        def.solid = false;
        table[kFirstLadder + state] = def;
    }
    for (std::size_t state = 0; state < kTorchStates; ++state) {
        const BlockTile tile = state == 0 ? BlockTile::Torch : BlockTile::WallTorch;
        BlockDefinition def = shapedBlock("torch", BlockShape::Torch, static_cast<std::uint8_t>(state), tile, tile, BlockTile::OakPlanks, 0,
                                          state == 0 ? BlockCategory::Utility : BlockCategory::Hidden);
        def.lightEmission = 14;
        def.solid = false;
        def.item = kFirstTorch;
        table[kFirstTorch + state] = def;
    }
    for (std::size_t wood = 0; wood < kWoods.size(); ++wood) {
        const BlockDefinition& planks = table[idOfName(kWoods[wood].planks)];
        const BlockTile doorTile = kWoods[wood].lower;
        const auto trapdoorBase = static_cast<BlockId>(kFirstTrapdoor + wood * kTrapdoorStates);
        for (std::size_t state = 0; state < kTrapdoorStates; ++state) {
            const bool open = (state & 4u) != 0;
            BlockDefinition def =
                shapedBlock(kWoods[wood].trapdoor, BlockShape::Trapdoor, static_cast<std::uint8_t>(state), doorTile, doorTile, doorTile,
                            open ? 0 : kPartialLight, state == 0 ? BlockCategory::Shaped : BlockCategory::Hidden);
            def.item = trapdoorBase;
            table[trapdoorBase + state] = def;
        }
        const auto signBase = static_cast<BlockId>(kFirstSign + wood * kSignStates);
        for (std::size_t state = 0; state < kSignStates; ++state) {
            BlockDefinition def = shapedBlock(kWoods[wood].sign, BlockShape::Sign, static_cast<std::uint8_t>(state), planks.top,
                                              planks.side, planks.bottom, 0, state == 0 ? BlockCategory::Shaped : BlockCategory::Hidden);
            def.solid = false;
            def.item = signBase;
            table[signBase + state] = def;
        }
        const auto beamBase = static_cast<BlockId>(kFirstBeam + wood * kBeamStates);
        for (std::size_t state = 0; state < kBeamStates; ++state) {
            BlockDefinition def =
                shapedBlock(kWoods[wood].beam, BlockShape::Beam, static_cast<std::uint8_t>(state), kWoods[wood].bark, kWoods[wood].bark,
                            kWoods[wood].bark, kPartialLight, state == 0 ? BlockCategory::Shaped : BlockCategory::Hidden);
            def.item = beamBase;
            table[beamBase + state] = def;
        }
    }
    for (std::size_t color = 0; color < kColorCount; ++color) {
        const auto wool = static_cast<BlockTile>(static_cast<std::uint32_t>(BlockTile::WoolWhite) + color);
        const auto carpet = static_cast<BlockId>(kFirstCarpet + color);
        BlockDefinition def = shapedBlock(kCarpetNames[color], BlockShape::Carpet, 0, wool, wool, wool, 0, BlockCategory::Colored);
        def.item = carpet;
        table[carpet] = def;
        const auto bannerBase = static_cast<BlockId>(kFirstBanner + color * kBannerStates);
        for (std::size_t state = 0; state < kBannerStates; ++state) {
            BlockDefinition banner = shapedBlock(kBannerNames[color], BlockShape::Banner, static_cast<std::uint8_t>(state), wool, wool,
                                                 wool, 0, state == 0 ? BlockCategory::Shaped : BlockCategory::Hidden);
            banner.solid = false;
            banner.item = bannerBase;
            table[bannerBase + state] = banner;
        }
    }
    for (std::size_t state = 0; state < kLanternStates; ++state) {
        const BlockTile tile = state == 0 ? BlockTile::Lantern : BlockTile::LanternHanging;
        BlockDefinition def = shapedBlock("lantern", BlockShape::Lantern, static_cast<std::uint8_t>(state), tile, tile, tile, 0,
                                          state == 0 ? BlockCategory::Utility : BlockCategory::Hidden);
        def.lightEmission = 15;
        def.solid = false;
        def.item = kFirstLantern;
        table[kFirstLantern + state] = def;
    }
    {
        BlockDefinition def = shapedBlock("chest", BlockShape::Chest, 0, BlockTile::Chest, BlockTile::Chest, BlockTile::Chest,
                                          kPartialLight, BlockCategory::Utility);
        def.item = kChest;
        table[kChest] = def;
    }
    {
        BlockDefinition def = cube("crafting_table", BlockTile::CraftingSide);
        def.top = BlockTile::CraftingTop;
        def.bottom = BlockTile::OakPlanks;
        def.item = kCraftingTable;
        def.category = BlockCategory::Utility;
        table[kCraftingTable] = def;
    }
    for (std::size_t state = 0; state < kFurnaceStates; ++state) {
        const bool lit = (state & 4u) != 0;
        BlockDefinition def = cube("furnace", BlockTile::PolishedAndesite);
        def.front = lit ? BlockTile::FurnaceLit : BlockTile::FurnaceFront;
        def.faced = true;
        def.state = static_cast<std::uint8_t>(state);
        def.lightEmission = lit ? 13 : 0;
        def.item = kFirstFurnace;
        def.category = state == 0 ? BlockCategory::Utility : BlockCategory::Hidden;
        table[kFirstFurnace + state] = def;
    }
    for (std::size_t state = 0; state < kBedStates; ++state) {
        const bool head = (state & 4u) != 0;
        BlockDefinition def =
            shapedBlock("bed", BlockShape::Bed, static_cast<std::uint8_t>(state), head ? BlockTile::BedHead : BlockTile::BedFoot,
                        BlockTile::BedSide, BlockTile::OakPlanks, 0, state == 0 ? BlockCategory::Utility : BlockCategory::Hidden);
        def.item = kFirstBed;
        table[kFirstBed + state] = def;
    }
    for (std::size_t state = 0; state < kFarmlandStates; ++state) {
        BlockDefinition def = shapedBlock("farmland", BlockShape::Farmland, static_cast<std::uint8_t>(state), BlockTile::Farmland,
                                          BlockTile::Dirt, BlockTile::Dirt, kPartialLight, BlockCategory::Hidden);
        def.item = kFirstFarmland;
        table[kFirstFarmland + state] = def;
    }
    for (std::size_t state = 0; state < kWheatStates; ++state) {
        BlockDefinition def = plantBlock("wheat", static_cast<BlockTile>(static_cast<std::uint32_t>(BlockTile::WheatSprout) + state));
        def.state = static_cast<std::uint8_t>(state);
        def.item = kFirstWheat;
        table[kFirstWheat + state] = def;
    }
    {
        BlockDefinition def = plantBlock("sapling", BlockTile::Sapling);
        def.item = kSapling;
        def.category = BlockCategory::Plants;
        table[kSapling] = def;
    }
    {
        BlockDefinition def = cube("waystone", BlockTile::RuneStone);
        def.lightEmission = 11;
        def.item = kWaystone;
        def.category = BlockCategory::Hidden;
        table[kWaystone] = def;
    }
    return table;
}

inline constexpr std::array<BlockDefinition, kBlockCount> kBlockTable = buildBlockTable();
}

namespace Blocks {
inline constexpr BlockId LastBlock = static_cast<BlockId>(detail::kBlockCount - 1);
inline constexpr BlockId FirstCube = detail::kFirstCube;
inline constexpr BlockId BirchPlanks = detail::idOfName("birch_planks");
inline constexpr BlockId SprucePlanks = detail::idOfName("spruce_planks");
inline constexpr BlockId CherryPlanks = detail::idOfName("cherry_planks");
inline constexpr BlockId JunglePlanks = detail::idOfName("jungle_planks");
inline constexpr BlockId AcaciaPlanks = detail::idOfName("acacia_planks");
inline constexpr BlockId StoneBricks = detail::idOfName("stone_bricks");
inline constexpr BlockId Glass = detail::idOfName("glass");
inline constexpr BlockId SeaLantern = detail::idOfName("sea_lantern");
inline constexpr BlockId Plaster = detail::idOfName("plaster");
inline constexpr BlockId WhiteConcrete = detail::idOfName("white_concrete");
inline constexpr BlockId WhiteWool = detail::idOfName("white_wool");
inline constexpr BlockId PaintedWhiteTerracotta = detail::idOfName("painted_white_terracotta");
inline constexpr BlockId GlassPane = detail::kGlassPane;
inline constexpr BlockId Ladder = detail::kFirstLadder;
inline constexpr BlockId Torch = detail::kFirstTorch;
inline constexpr BlockId OakFence = detail::kFirstFence;
inline constexpr BlockId OakGate = detail::kFirstGate;
inline constexpr BlockId OakDoor = detail::kFirstDoor;
inline constexpr BlockId FirstSlab = detail::kFirstSlab;
inline constexpr BlockId FirstStairs = detail::kFirstStairs;
inline constexpr BlockId FirstFence = detail::kFirstFence;
inline constexpr BlockId FirstWall = detail::kFirstWall;
inline constexpr BlockId FirstGate = detail::kFirstGate;
inline constexpr BlockId FirstDoor = detail::kFirstDoor;
inline constexpr BlockId OakTrapdoor = detail::kFirstTrapdoor;
inline constexpr BlockId FirstTrapdoor = detail::kFirstTrapdoor;
inline constexpr BlockId WhiteCarpet = detail::kFirstCarpet;
inline constexpr BlockId FirstCarpet = detail::kFirstCarpet;
inline constexpr BlockId Lantern = detail::kFirstLantern;
inline constexpr BlockId Chest = detail::kChest;
inline constexpr BlockId OakSign = detail::kFirstSign;
inline constexpr BlockId FirstSign = detail::kFirstSign;
inline constexpr BlockId WhiteBanner = detail::kFirstBanner;
inline constexpr BlockId FirstBanner = detail::kFirstBanner;
inline constexpr BlockId OakBeam = detail::kFirstBeam;
inline constexpr BlockId FirstBeam = detail::kFirstBeam;
inline constexpr BlockId CraftingTable = detail::kCraftingTable;
inline constexpr BlockId Furnace = detail::kFirstFurnace;
inline constexpr BlockId Bed = detail::kFirstBed;
inline constexpr BlockId Farmland = detail::kFirstFarmland;
inline constexpr BlockId Wheat = detail::kFirstWheat;
inline constexpr BlockId RipeWheat = static_cast<BlockId>(detail::kFirstWheat + detail::kWheatStates - 1);
inline constexpr BlockId Sapling = detail::kSapling;
inline constexpr BlockId Waystone = detail::kWaystone;
}

constexpr bool isRegisteredBlock(BlockId id)
{
    return id < detail::kBlockTable.size();
}

constexpr const BlockDefinition& blockDefinition(BlockId id)
{
    return detail::kBlockTable[isRegisteredBlock(id) ? id : Air];
}

constexpr bool isPlant(BlockId id) noexcept
{
    return blockDefinition(id).plant;
}
constexpr bool isOpenCell(BlockId id) noexcept
{
    return id == Air || isPlant(id);
}
constexpr bool isWheat(BlockId id) noexcept
{
    return id >= Blocks::Wheat && id <= Blocks::RipeWheat;
}
constexpr bool isFurnace(BlockId id) noexcept
{
    return id >= Blocks::Furnace && id < Blocks::Furnace + detail::kFurnaceStates;
}
constexpr bool isBed(BlockId id) noexcept
{
    return blockDefinition(id).shape == BlockShape::Bed;
}
constexpr bool isFarmland(BlockId id) noexcept
{
    return blockDefinition(id).shape == BlockShape::Farmland;
}
constexpr BlockTile faceTile(const BlockDefinition& block, int axis, int sign) noexcept
{
    if (axis == 1)
        return sign > 0 ? block.top : block.bottom;
    if (!block.faced)
        return block.side;
    const std::uint8_t facing = axis == 0 ? (sign > 0 ? East : West) : (sign > 0 ? South : North);
    return (block.state & 3u) == facing ? block.front : block.side;
}

constexpr bool isShaped(BlockId id)
{
    return blockDefinition(id).isShaped();
}
constexpr bool isSturdy(BlockId id)
{
    const BlockDefinition& definition = blockDefinition(id);
    return definition.shape == BlockShape::Cube && definition.solid && definition.occludesFaces;
}
constexpr bool isClimbable(BlockId id)
{
    return blockDefinition(id).shape == BlockShape::Ladder;
}
constexpr BlockId itemOf(BlockId id)
{
    const BlockDefinition& definition = blockDefinition(id);
    return definition.item != 0 ? definition.item : id;
}
constexpr BlockId withState(BlockId item, std::uint8_t state)
{
    return static_cast<BlockId>(item + state);
}

namespace detail {
constexpr std::size_t creativeCount()
{
    std::size_t count = 0;
    for (std::size_t id = 1; id < kBlockTable.size(); ++id)
        if (kBlockTable[id].category != BlockCategory::Hidden && kBlockTable[id].item == id)
            ++count;
    return count;
}
}

inline constexpr std::size_t kCreativeBlockCount = detail::creativeCount();
inline constexpr std::array<BlockId, kCreativeBlockCount> kCreativeBlocks = [] {
    std::array<BlockId, kCreativeBlockCount> blocks{};
    std::size_t index = 0;
    for (std::size_t category = 0; category < kCategoryCount; ++category) {
        for (std::size_t id = 1; id < detail::kBlockTable.size(); ++id) {
            const BlockDefinition& definition = detail::kBlockTable[id];
            if (definition.category == static_cast<BlockCategory>(category) && definition.item == id)
                blocks[index++] = static_cast<BlockId>(id);
        }
    }
    return blocks;
}();

struct CreativeTab {
    std::string_view name;
    std::size_t first = 0;
    std::size_t count = 0;
};

inline constexpr std::array<CreativeTab, kCategoryCount> kCreativeTabs = [] {
    constexpr std::array<std::string_view, kCategoryCount> names{ "Natural", "Wood", "Stone", "Color", "Shapes", "Utility", "Plants" };
    std::array<CreativeTab, kCategoryCount> tabs{};
    std::size_t first = 0;
    for (std::size_t category = 0; category < kCategoryCount; ++category) {
        std::size_t count = 0;
        for (std::size_t i = first;
             i < kCreativeBlocks.size() && blockDefinition(kCreativeBlocks[i]).category == static_cast<BlockCategory>(category); ++i)
            ++count;
        tabs[category] = { names[category], first, count };
        first += count;
    }
    return tabs;
}();

constexpr bool canSupportPlant(BlockId id)
{
    const BlockDefinition& definition = blockDefinition(id);
    return definition.solid && (definition.occludesFaces || definition.shape == BlockShape::Farmland);
}
}
