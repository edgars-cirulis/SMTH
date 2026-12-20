#pragma once

#include "Blocks.hpp"
#include "PlantSprites.hpp"

#include <array>
#include <cstdint>

namespace Engine::Voxel {
struct Rgb {
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
};

constexpr Rgb rgb(std::uint32_t hex)
{
    return { static_cast<float>((hex >> 16) & 255u) / 255.0f, static_cast<float>((hex >> 8) & 255u) / 255.0f,
             static_cast<float>(hex & 255u) / 255.0f };
}

constexpr Rgb mix(Rgb a, Rgb b, float t)
{
    return { a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t };
}

enum class MaterialPattern : std::uint8_t {
    Speckle,
    Brick,
    Planks,
    LogSide,
    Birch,
    LogEnd,
    GrassSide,
    Strata,
    Ore,
    Cobble,
    Leaves,
    Lava,
    Plant,
    Avatar,
};
inline constexpr std::uint32_t kMaterialPatternCount = static_cast<std::uint32_t>(MaterialPattern::Avatar) + 1;

enum class AvatarKind : std::uint8_t {
    Skin,
    Face,
    Hair,
    HairSide,
    Shirt,
    Pants,
    Shoe,
};

inline constexpr std::uint8_t kMaterialCutout = 1;
inline constexpr std::uint8_t kMaterialBiomeTint = 2;
inline constexpr std::uint8_t kMaterialGlowsEverywhere = 4;

struct MaterialDef {
    Rgb base0;
    Rgb base1;
    Rgb accent;
    Rgb detail;
    float roughness = 0.9f;
    float metallic = 0.0f;
    float featureRoughness = 0.5f;
    float featureMetallic = 0.0f;
    float emissive = 0.0f;
    float bevel = 0.8f;
    float relief = 0.0f;
    float variation = 0.5f;
    float param = 0.0f;
    std::uint8_t cells = 8;
    MaterialPattern pattern = MaterialPattern::Speckle;
    std::uint8_t flags = 0;
};

namespace detail {
constexpr MaterialDef speckle(std::uint32_t low,
                              std::uint32_t high,
                              float variation = 0.5f,
                              std::uint32_t fleck = 0,
                              float fleckChance = 0.0f,
                              std::uint8_t cells = 8)
{
    return { .base0 = rgb(low),
             .base1 = rgb(high),
             .accent = rgb(fleck != 0 ? fleck : low),
             .detail = rgb(fleck != 0 ? fleck : high),
             .relief = 0.6f,
             .variation = variation,
             .param = fleckChance,
             .cells = cells };
}

constexpr MaterialDef smooth(std::uint32_t low, std::uint32_t high, float roughness, float variation = 0.2f, std::uint8_t cells = 8)
{
    MaterialDef def = speckle(low, high, variation, 0, 0.0f, cells);
    def.roughness = roughness;
    def.relief = 0.25f;
    return def;
}

constexpr MaterialDef ore(std::uint32_t bodyLow,
                          std::uint32_t bodyHigh,
                          std::uint32_t oreA,
                          std::uint32_t oreB,
                          float density,
                          float roughness,
                          float metallic,
                          float emissive = 0.0f)
{
    return { .base0 = rgb(bodyLow),
             .base1 = rgb(bodyHigh),
             .accent = rgb(oreA),
             .detail = rgb(oreB),
             .featureRoughness = roughness,
             .featureMetallic = metallic,
             .emissive = emissive,
             .relief = 0.8f,
             .variation = 0.5f,
             .param = density,
             .pattern = MaterialPattern::Ore };
}

constexpr MaterialDef sideStrip(std::uint32_t dirtLow,
                                std::uint32_t dirtHigh,
                                std::uint32_t stripA,
                                std::uint32_t stripB,
                                float extraDepth,
                                std::uint8_t flags)
{
    return { .base0 = rgb(dirtLow),
             .base1 = rgb(dirtHigh),
             .accent = rgb(stripA),
             .detail = rgb(stripB),
             .relief = 0.7f,
             .variation = 0.55f,
             .param = extraDepth,
             .pattern = MaterialPattern::GrassSide,
             .flags = flags };
}

constexpr MaterialDef leaves(std::uint32_t low, std::uint32_t high, float holes, std::uint8_t extraFlags = 0)
{
    return { .base0 = rgb(low),
             .base1 = rgb(high),
             .accent = rgb(low),
             .detail = rgb(high),
             .roughness = 0.88f,
             .bevel = 0.6f,
             .relief = 0.55f,
             .variation = 0.8f,
             .param = holes,
             .pattern = MaterialPattern::Leaves,
             .flags = static_cast<std::uint8_t>(kMaterialCutout | extraFlags) };
}

constexpr MaterialDef avatar(AvatarKind kind,
                             std::uint32_t low,
                             std::uint32_t high,
                             std::uint32_t accent,
                             std::uint32_t second,
                             float roughness,
                             float relief,
                             float variation = 0.35f)
{
    return { .base0 = rgb(low),
             .base1 = rgb(high),
             .accent = rgb(accent),
             .detail = rgb(second),
             .roughness = roughness,
             .featureRoughness = roughness,
             .bevel = 0.5f,
             .relief = relief,
             .variation = variation,
             .param = static_cast<float>(kind),
             .cells = 16,
             .pattern = MaterialPattern::Avatar };
}

constexpr MaterialDef bark(std::uint32_t low, std::uint32_t high, std::uint32_t crevice, float crevices)
{
    return { .base0 = rgb(low),
             .base1 = rgb(high),
             .accent = rgb(crevice),
             .detail = rgb(crevice),
             .roughness = 0.95f,
             .bevel = 0.5f,
             .relief = 0.95f,
             .variation = 0.6f,
             .param = crevices,
             .pattern = MaterialPattern::LogSide };
}

constexpr MaterialDef rings(std::uint32_t low, std::uint32_t high, std::uint32_t rim)
{
    return { .base0 = rgb(low),
             .base1 = rgb(high),
             .accent = rgb(rim),
             .detail = rgb(rim),
             .roughness = 0.85f,
             .bevel = 0.5f,
             .relief = 0.35f,
             .variation = 0.4f,
             .pattern = MaterialPattern::LogEnd };
}

constexpr MaterialDef planks(std::uint32_t low, std::uint32_t high, std::uint32_t seam)
{
    return { .base0 = rgb(low),
             .base1 = rgb(high),
             .accent = rgb(seam),
             .detail = rgb(seam),
             .roughness = 0.78f,
             .bevel = 0.0f,
             .relief = 0.55f,
             .variation = 0.6f,
             .cells = 16,
             .pattern = MaterialPattern::Planks };
}

constexpr MaterialDef plant(std::uint32_t stem,
                            std::uint32_t shade,
                            std::uint32_t accent = 0,
                            std::uint32_t detail = 0,
                            std::uint8_t extraFlags = 0)
{
    return { .base0 = rgb(stem),
             .base1 = rgb(shade),
             .accent = rgb(accent != 0 ? accent : shade),
             .detail = rgb(detail != 0 ? detail : stem),
             .roughness = 0.85f,
             .bevel = 0.0f,
             .variation = 0.3f,
             .cells = 16,
             .pattern = MaterialPattern::Plant,
             .flags = static_cast<std::uint8_t>(kMaterialCutout | kMaterialBiomeTint | extraFlags) };
}

constexpr MaterialDef withTint(MaterialDef def)
{
    def.flags |= kMaterialBiomeTint;
    return def;
}

constexpr MaterialDef withPattern(MaterialDef def, MaterialPattern pattern, float param)
{
    def.pattern = pattern;
    def.param = param;
    return def;
}

constexpr MaterialDef withRoughness(MaterialDef def, float roughness)
{
    def.roughness = roughness;
    return def;
}

constexpr MaterialDef withRelief(MaterialDef def, float relief)
{
    def.relief = relief;
    return def;
}

constexpr MaterialDef withBevel(MaterialDef def, float bevel)
{
    def.bevel = bevel;
    return def;
}

struct MaterialEntry {
    BlockTile tile;
    MaterialDef def;
};

constexpr MaterialDef kStone = speckle(0x5a5855, 0x777570, 0.42f, 0x3f3d45, 0.07f);
constexpr MaterialDef kDeepslate = speckle(0x1e2027, 0x383c47, 0.45f, 0x4a4f5a, 0.06f);
}

inline constexpr std::array<detail::MaterialEntry, kBlockTileCount> kMaterialEntries{ {
    { BlockTile::GrassTop, detail::withTint(detail::speckle(0x3f6a04, 0x6c9a07, 0.6f)) },
    { BlockTile::GrassSide, detail::sideStrip(0x6e3a1f, 0x8f5230, 0x4a7a08, 0x6c9a07, 0.0f, kMaterialBiomeTint) },
    { BlockTile::Dirt, detail::speckle(0x6e3a1f, 0x8f5230, 0.45f, 0x55301a, 0.08f) },
    { BlockTile::Stone, detail::kStone },
    { BlockTile::Sand, detail::withRelief(detail::withRoughness(detail::speckle(0xe0ab62, 0xf2c883, 0.35f, 0, 0.0f, 16), 0.95f), 0.3f) },
    { BlockTile::WoodSide, detail::bark(0x5a3418, 0x7e4c24, 0x2a160b, 0.22f) },
    { BlockTile::WoodEnd, detail::rings(0xb07a40, 0xc9925a, 0x4e2a14) },
    { BlockTile::Leaves, detail::leaves(0x2f6b1f, 0x55a03a, 0.20f, kMaterialBiomeTint) },
    { BlockTile::Brick,
      { .base0 = rgb(0x9a4a38),
        .base1 = rgb(0xb55f46),
        .accent = rgb(0xa89a8b),
        .detail = rgb(0xa89a8b),
        .roughness = 0.85f,
        .bevel = 0.0f,
        .relief = 0.9f,
        .variation = 0.7f,
        .cells = 16,
        .pattern = MaterialPattern::Brick } },
    { BlockTile::Moss, detail::withTint(detail::speckle(0x46522b, 0x6f7a4a, 0.7f)) },
    { BlockTile::Water, detail::withRelief(detail::smooth(0x2d59cb, 0x5c8cf0, 0.08f), 0.0f) },
    { BlockTile::Snow, detail::smooth(0xdbe8fa, 0xf3f8fe, 0.75f, 0.10f) },
    { BlockTile::Clay, detail::smooth(0x94a0b0, 0xa9b3c1, 0.78f, 0.25f) },
    { BlockTile::AutumnLeaves, detail::leaves(0xa8461a, 0xe08a2f, 0.20f) },
    { BlockTile::PineLeaves, detail::leaves(0x1d4a34, 0x3a7a58, 0.16f) },
    { BlockTile::DarkStone, detail::speckle(0x2a2c33, 0x595c67, 0.42f, 0x1f2026, 0.07f) },
    { BlockTile::BirchBark,
      { .base0 = rgb(0xd6d2c4),
        .base1 = rgb(0xeceae0),
        .accent = rgb(0x3a3733),
        .detail = rgb(0x66625b),
        .roughness = 0.9f,
        .bevel = 0.5f,
        .relief = 0.6f,
        .variation = 0.35f,
        .param = 0.11f,
        .pattern = MaterialPattern::Birch } },
    { BlockTile::PineBark, detail::bark(0x3c2f22, 0x5c4730, 0x1c150e, 0.26f) },
    { BlockTile::Cobblestone,
      { .base0 = rgb(0x625e68),
        .base1 = rgb(0x8f8994),
        .accent = rgb(0x3b3940),
        .detail = rgb(0x3b3940),
        .relief = 1.1f,
        .variation = 0.5f,
        .param = 5.0f,
        .cells = 16,
        .pattern = MaterialPattern::Cobble } },
    { BlockTile::Granite, detail::speckle(0x7d4c3e, 0xa06b57, 0.45f, 0x553529, 0.07f) },
    { BlockTile::Glowstone,
      { .base0 = rgb(0xc88a22),
        .base1 = rgb(0xf6c648),
        .accent = rgb(0xfff0a0),
        .detail = rgb(0xffe27a),
        .roughness = 0.5f,
        .featureRoughness = 0.4f,
        .emissive = 1.0f,
        .relief = 0.8f,
        .variation = 0.9f,
        .param = 0.18f,
        .flags = kMaterialGlowsEverywhere } },
    { BlockTile::Bedrock, detail::withRelief(detail::speckle(0x17171b, 0x34343c, 0.6f, 0x0d0d10, 0.12f), 0.9f) },
    { BlockTile::Gravel,
      { .base0 = rgb(0x6f6962),
        .base1 = rgb(0xa89f94),
        .accent = rgb(0x544f49),
        .detail = rgb(0x544f49),
        .roughness = 0.95f,
        .relief = 1.2f,
        .variation = 0.6f,
        .param = 3.4f,
        .cells = 16,
        .pattern = MaterialPattern::Cobble } },
    { BlockTile::Sandstone,
      detail::withRelief(detail::withPattern(detail::speckle(0xd9a35e, 0xeec27e, 0.4f), MaterialPattern::Strata, 0.0f), 0.4f) },
    { BlockTile::RedSand, detail::withRelief(detail::withRoughness(detail::speckle(0xb8601f, 0xd98040, 0.4f, 0, 0.0f, 16), 0.95f), 0.3f) },
    { BlockTile::Terracotta, detail::withRelief(detail::speckle(0x84503a, 0x9a6248, 0.25f), 0.3f) },
    { BlockTile::TerracottaOrange, detail::withRelief(detail::speckle(0x8d4619, 0xa9561f, 0.25f), 0.3f) },
    { BlockTile::TerracottaYellow, detail::withRelief(detail::speckle(0x9a6c1a, 0xbc8a24, 0.25f), 0.3f) },
    { BlockTile::TerracottaWhite, detail::withRelief(detail::speckle(0xbc9b8a, 0xd8b6a4, 0.25f), 0.3f) },
    { BlockTile::TerracottaRed, detail::withRelief(detail::speckle(0x7f3226, 0x97402f, 0.25f), 0.3f) },
    { BlockTile::TerracottaBrown, detail::withRelief(detail::speckle(0x432b1d, 0x523725, 0.25f), 0.3f) },
    { BlockTile::Ice, detail::withRelief(detail::smooth(0x8fb4e8, 0xaecbf2, 0.12f, 0.3f), 0.0f) },
    { BlockTile::PackedIce, detail::smooth(0x7aa0dd, 0x99bbea, 0.28f, 0.3f) },
    { BlockTile::PodzolTop, detail::speckle(0x3d2c10, 0x66491f, 0.5f, 0x7a5a28, 0.10f) },
    { BlockTile::PodzolSide, detail::sideStrip(0x5e3418, 0x80482a, 0x4a3512, 0x66491f, 0.0f, 0) },
    { BlockTile::Mud, detail::smooth(0x2e2725, 0x453b36, 0.45f, 0.5f) },
    { BlockTile::CactusSide, detail::withRelief(detail::speckle(0x0e6a22, 0x25a040, 0.35f, 0xdfe6b0, 0.05f), 0.4f) },
    { BlockTile::CactusTop, detail::rings(0x14702a, 0x218e38, 0x0a4f1a) },
    { BlockTile::Lava,
      { .base0 = rgb(0x6a1404),
        .base1 = rgb(0xe8530f),
        .accent = rgb(0xffc040),
        .detail = rgb(0xfff0b0),
        .roughness = 0.55f,
        .featureRoughness = 0.4f,
        .emissive = 1.5f,
        .bevel = 0.3f,
        .relief = 0.4f,
        .variation = 1.0f,
        .pattern = MaterialPattern::Lava,
        .flags = kMaterialGlowsEverywhere } },
    { BlockTile::CherryLeaves, detail::leaves(0xd68fb0, 0xf7d3e6, 0.22f) },
    { BlockTile::CherryBark, detail::bark(0x50303f, 0x7a4d62, 0x2a1520, 0.2f) },
    { BlockTile::Diorite, detail::speckle(0xb6b4b0, 0xd8d6d0, 0.35f, 0x8d8b88, 0.10f) },
    { BlockTile::Andesite, detail::speckle(0x6b6d6a, 0x8a8c88, 0.42f, 0x5a5c59, 0.09f) },
    { BlockTile::Tuff, detail::speckle(0x4d5142, 0x6a705a, 0.5f, 0x3a3d2f, 0.08f) },
    { BlockTile::DryGrassTop, detail::speckle(0x8f7a24, 0xbca83f, 0.6f) },
    { BlockTile::DryGrassSide, detail::sideStrip(0x6e3a1f, 0x8f5230, 0x9a8530, 0xbca83f, 0.0f, 0) },
    { BlockTile::CoalOre, detail::ore(0x5a5855, 0x777570, 0x15151a, 0x2c2c33, 0.45f, 0.35f, 0.0f) },
    { BlockTile::IronOre, detail::ore(0x5a5855, 0x777570, 0xc9a68c, 0xb08a70, 0.42f, 0.38f, 0.7f) },
    { BlockTile::CopperOre, detail::ore(0x5a5855, 0x777570, 0xd08050, 0x4aa58d, 0.42f, 0.38f, 0.8f) },
    { BlockTile::GoldOre, detail::ore(0x5a5855, 0x777570, 0xf2c640, 0xd49a20, 0.4f, 0.28f, 0.9f) },
    { BlockTile::DiamondOre, detail::ore(0x5a5855, 0x777570, 0x5fe8e0, 0x9ff6f0, 0.38f, 0.1f, 0.15f, 0.12f) },
    { BlockTile::LapisOre, detail::ore(0x5a5855, 0x777570, 0x2f4fb8, 0x5b7ae0, 0.45f, 0.3f, 0.0f) },
    { BlockTile::RedstoneOre, detail::ore(0x5a5855, 0x777570, 0xb01616, 0xff3a2a, 0.45f, 0.4f, 0.0f, 0.55f) },
    { BlockTile::DeepCoalOre, detail::ore(0x1e2027, 0x383c47, 0x15151a, 0x35353d, 0.45f, 0.35f, 0.0f) },
    { BlockTile::DeepIronOre, detail::ore(0x1e2027, 0x383c47, 0xc9a68c, 0xb08a70, 0.42f, 0.38f, 0.7f) },
    { BlockTile::DeepCopperOre, detail::ore(0x1e2027, 0x383c47, 0xd08050, 0x4aa58d, 0.42f, 0.38f, 0.8f) },
    { BlockTile::DeepGoldOre, detail::ore(0x1e2027, 0x383c47, 0xf2c640, 0xd49a20, 0.4f, 0.28f, 0.9f) },
    { BlockTile::DeepDiamondOre, detail::ore(0x1e2027, 0x383c47, 0x5fe8e0, 0x9ff6f0, 0.38f, 0.1f, 0.15f, 0.12f) },
    { BlockTile::DeepLapisOre, detail::ore(0x1e2027, 0x383c47, 0x2f4fb8, 0x5b7ae0, 0.45f, 0.3f, 0.0f) },
    { BlockTile::DeepRedstoneOre, detail::ore(0x1e2027, 0x383c47, 0xb01616, 0xff3a2a, 0.45f, 0.4f, 0.0f, 0.55f) },
    { BlockTile::DarkOakLeaves, detail::leaves(0x1d4413, 0x3d7a28, 0.18f, kMaterialBiomeTint) },
    { BlockTile::DarkOakBark, detail::bark(0x2a1a0e, 0x46321d, 0x130b05, 0.24f) },
    { BlockTile::Calcite, detail::smooth(0xd2d6d6, 0xeaeded, 0.8f, 0.2f) },
    { BlockTile::Deepslate, detail::kDeepslate },
    { BlockTile::CoarseDirt, detail::speckle(0x3e1d10, 0x5c3018, 0.5f, 0x6c6258, 0.10f) },
    { BlockTile::OakPlanks, detail::planks(0xa8662f, 0xc9864a, 0x5c3219) },
    { BlockTile::DarkOakPlanks, detail::planks(0x4e2815, 0x6a3a1e, 0x26120a) },
    { BlockTile::SnowyGrass, detail::sideStrip(0x6e3a1f, 0x8f5230, 0xe6f0fb, 0xf8fbff, 2.0f, 0) },
    { BlockTile::AetherCrystalOre, detail::ore(0x1c2a3c, 0x2c4058, 0x23b6dd, 0x8af0ff, 0.5f, 0.15f, 0.1f, 1.4f) },
    { BlockTile::ShortGrass, detail::plant(0x3f7a14, 0x6aa828) },
    { BlockTile::TallGrass, detail::plant(0x3b7412, 0x68a626) },
    { BlockTile::Fern, detail::plant(0x2f6a1c, 0x4f9a30) },
    { BlockTile::Dandelion, detail::plant(0x3f7a14, 0x5a9a22, 0xfce63a, 0xd8b010) },
    { BlockTile::Poppy, detail::plant(0x3f7a14, 0x5a9a22, 0xd8281e, 0x1a1010) },
    { BlockTile::Cornflower, detail::plant(0x3f7a14, 0x5a9a22, 0x4a7ae8, 0x9ab4fa) },
    { BlockTile::OxeyeDaisy, detail::plant(0x3f7a14, 0x5a9a22, 0xf4f4f0, 0xf0c820) },
    { BlockTile::Allium, detail::plant(0x3f7a14, 0x5a9a22, 0xb060d8, 0x8a40b8) },
    { BlockTile::PinkTulip, detail::plant(0x3f7a14, 0x5a9a22, 0xf090b8, 0xd06090) },
    { BlockTile::DeadBush, detail::plant(0x6b4b30, 0x8a6540) },
    { BlockTile::RedMushroom, detail::plant(0xd9d0b4, 0xbfb496, 0xd03a30, 0xf4f0e0) },
    { BlockTile::BrownMushroom, detail::plant(0xd9d0b4, 0xbfb496, 0x8a5a34, 0xc9a880) },
    { BlockTile::SugarCane, detail::plant(0x5a9030, 0x84b84a, 0x3d6a1f) },
    { BlockTile::Bush, detail::plant(0x2a5a18, 0x437a28) },
    { BlockTile::Heather, detail::plant(0x3a6a22, 0x587f34, 0xa373be, 0xc590dc) },
    { BlockTile::AvatarSkin, detail::avatar(AvatarKind::Skin, 0xd9a07c, 0xe8b894, 0xc98a68, 0xb97a5a, 0.62f, 0.22f, 0.25f) },
    { BlockTile::AvatarFace, detail::avatar(AvatarKind::Face, 0xd9a07c, 0xe8b894, 0x4a2c16, 0x3a78c8, 0.58f, 0.30f, 0.25f) },
    { BlockTile::AvatarHair, detail::avatar(AvatarKind::Hair, 0x3a2412, 0x5e3a1c, 0x2a190c, 0x7a4e28, 0.46f, 0.55f, 0.55f) },
    { BlockTile::AvatarHairSide, detail::avatar(AvatarKind::HairSide, 0x3a2412, 0x5e3a1c, 0xd9a07c, 0xe8b894, 0.50f, 0.50f, 0.55f) },
    { BlockTile::AvatarShirt, detail::avatar(AvatarKind::Shirt, 0x2f8aa8, 0x3aa0bf, 0x216a82, 0x62bcd2, 0.88f, 0.34f, 0.30f) },
    { BlockTile::AvatarPants, detail::avatar(AvatarKind::Pants, 0x2e3f86, 0x3a4fa0, 0x222f66, 0x5565b8, 0.90f, 0.34f, 0.30f) },
    { BlockTile::AvatarShoe, detail::avatar(AvatarKind::Shoe, 0x4a3426, 0x5e4432, 0x20150f, 0x8a6a4a, 0.70f, 0.30f, 0.40f) },
} };

constexpr bool materialEntriesComplete()
{
    std::array<bool, kBlockTileCount> seen{};
    for (const detail::MaterialEntry& entry : kMaterialEntries) {
        const auto index = static_cast<std::size_t>(entry.tile);
        if (index >= kBlockTileCount || seen[index])
            return false;
        seen[index] = true;
    }
    for (bool present : seen) {
        if (!present)
            return false;
    }
    return true;
}
static_assert(materialEntriesComplete(), "Every block tile needs exactly one material.");

inline constexpr std::array<MaterialDef, kBlockTileCount> kMaterials = [] {
    std::array<MaterialDef, kBlockTileCount> table{};
    for (const detail::MaterialEntry& entry : kMaterialEntries)
        table[static_cast<std::size_t>(entry.tile)] = entry.def;
    return table;
}();

constexpr const MaterialDef& material(BlockTile tile)
{
    return kMaterials[static_cast<std::size_t>(tile)];
}

constexpr bool isPlantMaterial(BlockTile tile)
{
    return static_cast<std::uint32_t>(tile) >= kFirstPlantTile && static_cast<std::uint32_t>(tile) <= kLastPlantTile;
}

constexpr float spriteCoverage(BlockTile tile)
{
    return static_cast<float>(plantSprite(tile).covered()) / static_cast<float>(kSpritePixels);
}

namespace detail {
constexpr std::uint32_t iconHash(int x, int y, int salt)
{
    std::uint32_t h = static_cast<std::uint32_t>(x) * 0x8da6b343u ^ static_cast<std::uint32_t>(y) * 0xd8163841u ^
                      static_cast<std::uint32_t>(salt) * 0xcb1ab31fu;
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    h ^= h >> 16;
    return h;
}

constexpr float iconRandom(int x, int y, int salt)
{
    return static_cast<float>(iconHash(x, y, salt) & 0xffffffu) / 16777215.0f;
}

constexpr Rgb shade(Rgb color, float factor)
{
    return { color.r * factor, color.g * factor, color.b * factor };
}
}

constexpr Rgb iconCell(BlockTile tile, bool topFace, int x, int y, int n)
{
    const MaterialDef& def = material(tile);
    const int salt = static_cast<int>(tile) * 2 + (topFace ? 1 : 0);
    const float jitter = 1.0f + (detail::iconRandom(x, y, salt + 91) - 0.5f) * def.variation * 0.45f;
    Rgb color = detail::shade(mix(def.base0, def.base1, detail::iconRandom(x, y, salt)), jitter);

    switch (def.pattern) {
        case MaterialPattern::GrassSide: {
            const bool strip = topFace || y == 0 || (y == 1 && detail::iconRandom(x, y, salt + 3) < 0.5f);
            if (strip)
                color = detail::shade(mix(def.accent, def.detail, detail::iconRandom(x, y, salt + 5)), jitter);
            break;
        }
        case MaterialPattern::Ore:
            if (detail::iconRandom(x, y, salt + 7) < def.param * 0.75f)
                color = mix(def.accent, def.detail, detail::iconRandom(x, y, salt + 9));
            break;
        case MaterialPattern::Brick: {
            const bool mortarRow = (y % 2) == 1;
            const bool mortarColumn = ((x + (y / 2) * 2) % 4) == 0;
            if (mortarRow || mortarColumn)
                color = detail::shade(def.accent, jitter);
            break;
        }
        case MaterialPattern::Planks:
            if ((y % 2) == 1 && detail::iconRandom(x, y, salt + 11) < 0.7f)
                color = detail::shade(mix(color, def.accent, 0.55f), 1.0f);
            break;
        case MaterialPattern::LogEnd: {
            const int dx = detail::abs(2 * x - (n - 1));
            const int dy = detail::abs(2 * y - (n - 1));
            const int ring = dx > dy ? dx : dy;
            if (ring >= n - 1)
                color = def.accent;
            else
                color = mix(def.base0, def.base1, ((ring + 1) / 2) % 2 == 0 ? 0.2f : 0.8f);
            break;
        }
        case MaterialPattern::LogSide:
        case MaterialPattern::Birch:
            if (detail::iconRandom(x, y, salt + 13) < def.param * 0.8f)
                color = def.accent;
            break;
        case MaterialPattern::Leaves:
            if (detail::iconRandom(x, y, salt + 15) < def.param)
                color = detail::shade(color, 0.45f);
            break;
        case MaterialPattern::Cobble:
            if (detail::iconRandom(x, y, salt + 17) < 0.2f)
                color = def.accent;
            break;
        case MaterialPattern::Lava:
            color = mix(def.base1, def.accent, detail::iconRandom(x, y, salt + 19));
            break;
        case MaterialPattern::Speckle:
            if (def.param > 0.0f && detail::iconRandom(x, y, salt + 21) < def.param)
                color = mix(def.accent, def.detail, detail::iconRandom(x, y, salt + 23));
            break;
        case MaterialPattern::Strata:
        case MaterialPattern::Plant:
        case MaterialPattern::Avatar:
            break;
    }
    return color;
}

constexpr Rgb plantIconColor(BlockTile tile, std::uint8_t paletteIndex)
{
    const MaterialDef& def = material(tile);
    switch (paletteIndex) {
        case 1:
            return def.base0;
        case 2:
            return def.base1;
        case 3:
            return def.accent;
        default:
            return def.detail;
    }
}
}
