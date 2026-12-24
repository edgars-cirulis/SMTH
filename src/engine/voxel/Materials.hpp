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
    Glass,
    Ladder,
    Torch,
    Door,
    Frame,
    Books,
    Lantern,
    Chest,
    Panel,
    Weave,
    Turf,
    Workshop,
};
inline constexpr std::uint32_t kMaterialPatternCount = static_cast<std::uint32_t>(MaterialPattern::Workshop) + 1;

enum class PanelStyle : std::uint8_t {
    Polished,
    Plate,
    Cut,
};

enum class WeaveStyle : std::uint8_t {
    Knit,
    Straw,
};

enum class BrickStyle : std::uint8_t {
    Tiles = 1,
    Bricks,
    Shingles,
};

enum class WorkshopKind : std::uint8_t {
    TableTop,
    TableSide,
    FurnaceCold,
    FurnaceLit,
    BedHead,
    BedFoot,
    BedSide,
    Farmland,
    Runes,
};

enum class AvatarKind : std::uint8_t {
    Skin,
    Face,
    Hair,
    HairSide,
    Shirt,
    Pants,
    Shoe,
};

inline constexpr std::uint8_t kMaterialCells = 16;
inline constexpr std::uint8_t kMaterialCutout = 1;
inline constexpr std::uint8_t kMaterialBiomeTint = 2;
inline constexpr std::uint8_t kMaterialGlowsEverywhere = 4;
inline constexpr std::uint8_t kMaterialPatchy = 8;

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
    std::uint8_t cells = kMaterialCells;
    MaterialPattern pattern = MaterialPattern::Speckle;
    std::uint8_t flags = 0;
};

namespace detail {
constexpr std::uint32_t scaleHex(std::uint32_t hex, float factor)
{
    const auto channel = [factor, hex](std::uint32_t shift) {
        const float value = static_cast<float>((hex >> shift) & 255u) * factor;
        return static_cast<std::uint32_t>(value > 255.0f ? 255.0f : value);
    };
    return (channel(16) << 16) | (channel(8) << 8) | channel(0);
}

constexpr MaterialDef speckle(std::uint32_t low,
                              std::uint32_t high,
                              float variation = 0.5f,
                              std::uint32_t fleck = 0,
                              float fleckChance = 0.0f)
{
    return { .base0 = rgb(low),
             .base1 = rgb(high),
             .accent = rgb(fleck != 0 ? fleck : low),
             .detail = rgb(fleck != 0 ? fleck : high),
             .bevel = 0.1f,
             .relief = 0.2f,
             .variation = variation,
             .param = fleckChance };
}

constexpr MaterialDef smooth(std::uint32_t low, std::uint32_t high, float roughness, float variation = 0.2f)
{
    MaterialDef def = speckle(low, high, variation, 0, 0.0f);
    def.roughness = roughness;
    def.relief = 0.0f;
    def.bevel = 0.0f;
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
             .bevel = 0.2f,
             .relief = 0.45f,
             .variation = 0.35f,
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
             .bevel = 0.1f,
             .relief = 0.28f,
             .variation = 0.35f,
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
             .bevel = 0.35f,
             .relief = 0.5f,
             .variation = 0.6f,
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
             .relief = relief * 0.5f,
             .variation = variation,
             .param = static_cast<float>(kind),
             .pattern = MaterialPattern::Avatar };
}

constexpr MaterialDef workshop(WorkshopKind kind,
                               std::uint32_t low,
                               std::uint32_t high,
                               std::uint32_t accent,
                               std::uint32_t second,
                               float roughness,
                               float relief,
                               float emissive = 0.0f)
{
    return { .base0 = rgb(low),
             .base1 = rgb(high),
             .accent = rgb(accent),
             .detail = rgb(second),
             .roughness = roughness,
             .featureRoughness = roughness,
             .emissive = emissive,
             .bevel = 0.4f,
             .relief = relief,
             .variation = 0.4f,
             .param = static_cast<float>(kind),
             .pattern = MaterialPattern::Workshop };
}

constexpr MaterialDef hide(std::uint32_t low, std::uint32_t high, std::uint32_t fleck, float fleckChance, float roughness, float relief)
{
    MaterialDef def = speckle(low, high, 0.45f, fleck, fleckChance);
    def.roughness = roughness;
    def.relief = relief;
    def.bevel = 0.3f;
    return def;
}

constexpr MaterialDef glowing(std::uint32_t low, std::uint32_t high, float emissive)
{
    MaterialDef def = speckle(low, high, 0.1f, high, 1.0f);
    def.emissive = emissive;
    def.relief = 0.0f;
    def.bevel = 0.0f;
    def.roughness = 0.2f;
    def.flags = kMaterialGlowsEverywhere;
    return def;
}

constexpr MaterialDef bark(std::uint32_t low, std::uint32_t high, std::uint32_t crevice, float crevices)
{
    return { .base0 = rgb(low),
             .base1 = rgb(high),
             .accent = rgb(crevice),
             .detail = rgb(crevice),
             .roughness = 0.95f,
             .bevel = 0.2f,
             .relief = 0.55f,
             .variation = 0.4f,
             .param = crevices,
             .pattern = MaterialPattern::LogSide };
}

constexpr MaterialDef stripped(std::uint32_t low, std::uint32_t high)
{
    MaterialDef def = bark(low, high, low, 0.0f);
    def.roughness = 0.85f;
    def.bevel = 0.0f;
    def.relief = 0.10f;
    def.variation = 0.4f;
    return def;
}

constexpr MaterialDef rings(std::uint32_t low, std::uint32_t high, std::uint32_t rim)
{
    return { .base0 = rgb(low),
             .base1 = rgb(high),
             .accent = rgb(rim),
             .detail = rgb(rim),
             .roughness = 0.85f,
             .bevel = 0.0f,
             .relief = 0.12f,
             .variation = 0.25f,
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
             .relief = 0.20f,
             .variation = 0.5f,
             .pattern = MaterialPattern::Planks };
}

constexpr MaterialDef plant(std::uint32_t stem,
                            std::uint32_t shade,
                            std::uint32_t accent = 0,
                            std::uint32_t detail = 0,
                            std::uint8_t tint = kMaterialBiomeTint)
{
    return { .base0 = rgb(stem),
             .base1 = rgb(shade),
             .accent = rgb(accent != 0 ? accent : shade),
             .detail = rgb(detail != 0 ? detail : stem),
             .roughness = 0.85f,
             .bevel = 0.0f,
             .variation = 0.3f,
             .pattern = MaterialPattern::Plant,
             .flags = static_cast<std::uint8_t>(kMaterialCutout | tint) };
}

constexpr MaterialDef meadow(std::uint32_t low, std::uint32_t high, float variation)
{
    MaterialDef def = speckle(low, high, variation);
    def.flags |= kMaterialBiomeTint | kMaterialPatchy;
    def.relief = 0.36f;
    def.bevel = 0.0f;
    def.pattern = MaterialPattern::Turf;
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

constexpr MaterialDef panel(std::uint32_t low, std::uint32_t high, std::uint32_t groove, PanelStyle style, float roughness = 0.6f)
{
    return { .base0 = rgb(low),
             .base1 = rgb(high),
             .accent = rgb(groove),
             .detail = rgb(scaleHex(high, 1.12f)),
             .roughness = roughness,
             .featureRoughness = roughness,
             .bevel = 0.0f,
             .relief = 0.14f,
             .variation = 0.3f,
             .param = static_cast<float>(style),
             .pattern = MaterialPattern::Panel };
}

constexpr MaterialDef weave(std::uint32_t low, std::uint32_t high, std::uint32_t band, WeaveStyle style, float relief)
{
    return { .base0 = rgb(low),
             .base1 = rgb(high),
             .accent = rgb(band),
             .detail = rgb(band),
             .roughness = 0.96f,
             .bevel = 0.0f,
             .relief = relief,
             .variation = 0.5f,
             .param = static_cast<float>(style),
             .pattern = MaterialPattern::Weave };
}

constexpr MaterialDef bricks(std::uint32_t low,
                             std::uint32_t high,
                             std::uint32_t mortar,
                             BrickStyle style = BrickStyle::Bricks,
                             float patches = 0.0f,
                             std::uint32_t patch = 0)
{
    return { .base0 = rgb(low),
             .base1 = rgb(high),
             .accent = rgb(mortar),
             .detail = rgb(patches > 0.0f ? patch : mortar),
             .roughness = 0.85f,
             .bevel = 0.0f,
             .relief = style == BrickStyle::Shingles ? 0.42f : 0.24f,
             .variation = 0.55f,
             .param = static_cast<float>(style) + patches,
             .pattern = MaterialPattern::Brick };
}

constexpr MaterialDef metal(std::uint32_t low, std::uint32_t high, float roughness, float metallic)
{
    MaterialDef def = panel(low, high, scaleHex(low, 0.72f), PanelStyle::Plate, roughness);
    def.metallic = metallic;
    def.featureMetallic = metallic;
    return def;
}

constexpr MaterialDef forged(std::uint32_t low, std::uint32_t high, float roughness, float metallic)
{
    MaterialDef def = withRelief(smooth(low, high, roughness, 0.10f), 0.0f);
    def.metallic = metallic;
    def.featureMetallic = metallic;
    return def;
}

constexpr MaterialDef framed(std::uint32_t low, std::uint32_t high, std::uint32_t beam, std::uint32_t inner, float variant, float roughness)
{
    return { .base0 = rgb(low),
             .base1 = rgb(high),
             .accent = rgb(beam),
             .detail = rgb(inner),
             .roughness = roughness,
             .featureRoughness = roughness,
             .bevel = 0.0f,
             .relief = 0.22f,
             .variation = 0.2f,
             .param = variant,
             .pattern = MaterialPattern::Frame };
}

constexpr MaterialDef glass(std::uint32_t frame, std::uint32_t glint)
{
    return { .base0 = rgb(frame),
             .base1 = rgb(glint),
             .accent = rgb(glint),
             .detail = rgb(frame),
             .roughness = 0.08f,
             .featureRoughness = 0.05f,
             .bevel = 0.0f,
             .relief = 0.0f,
             .variation = 0.1f,
             .pattern = MaterialPattern::Glass,
             .flags = kMaterialCutout };
}

constexpr MaterialDef door(std::uint32_t low, std::uint32_t high, std::uint32_t panel, std::uint32_t seam, float upper)
{
    return { .base0 = rgb(low),
             .base1 = rgb(high),
             .accent = rgb(panel),
             .detail = rgb(seam),
             .roughness = 0.78f,
             .bevel = 0.0f,
             .relief = 0.3f,
             .variation = 0.5f,
             .param = upper,
             .pattern = MaterialPattern::Door,
             .flags = upper > 0.5f ? kMaterialCutout : std::uint8_t{ 0 } };
}

constexpr MaterialDef lantern(float glowOffset)
{
    return { .base0 = rgb(0x24262c),
             .base1 = rgb(0x464a53),
             .accent = rgb(0xff9f2e),
             .detail = rgb(0xfff0b4),
             .roughness = 0.45f,
             .metallic = 0.85f,
             .featureRoughness = 0.35f,
             .emissive = 1.7f,
             .bevel = 0.0f,
             .relief = 0.1f,
             .variation = 0.3f,
             .param = glowOffset,
             .pattern = MaterialPattern::Lantern };
}

constexpr MaterialDef chest()
{
    return { .base0 = rgb(0x8f5c2c),
             .base1 = rgb(0xb47a40),
             .accent = rgb(0x4a4c53),
             .detail = rgb(0xd0a64c),
             .roughness = 0.78f,
             .featureRoughness = 0.5f,
             .featureMetallic = 0.7f,
             .bevel = 0.0f,
             .relief = 0.3f,
             .variation = 0.45f,
             .pattern = MaterialPattern::Chest };
}

struct MaterialEntry {
    BlockTile tile;
    MaterialDef def;
};

constexpr std::uint32_t kStoneLow = 0x6c6a69;
constexpr std::uint32_t kStoneHigh = 0x8a8785;
constexpr std::uint32_t kSlateLow = 0x32343c;
constexpr std::uint32_t kSlateHigh = 0x4a4d57;
constexpr std::uint32_t kDirtLow = 0x664630;
constexpr std::uint32_t kDirtHigh = 0x866044;
constexpr MaterialDef kStone = speckle(kStoneLow, kStoneHigh, 0.22f, 0x5b5958, 0.05f);
constexpr MaterialDef kDeepslate = speckle(kSlateLow, kSlateHigh, 0.25f, 0x5b5f6b, 0.03f);
}

inline constexpr std::array<detail::MaterialEntry, kLastAvatarTile + 1> kLegacyEntries{ {
    { BlockTile::GrassTop, detail::meadow(0x5b7540, 0x839b60, 0.35f) },
    { BlockTile::GrassSide, detail::sideStrip(detail::kDirtLow, detail::kDirtHigh, 0x5b7540, 0x839b60, 0.0f, kMaterialBiomeTint) },
    { BlockTile::Dirt, detail::speckle(detail::kDirtLow, detail::kDirtHigh, 0.25f, 0x5a3c28, 0.05f) },
    { BlockTile::Stone, detail::kStone },
    { BlockTile::Sand, detail::withRelief(detail::withRoughness(detail::speckle(0xdcc08a, 0xedd6a3, 0.15f), 0.95f), 0.08f) },
    { BlockTile::WoodSide, detail::bark(0x6a4a30, 0x8a6444, 0x40291a, 0.20f) },
    { BlockTile::WoodEnd, detail::rings(0xa97c48, 0xc1965e, 0x54371f) },
    { BlockTile::Leaves, detail::leaves(0x3e5d36, 0x668758, 0.20f, kMaterialBiomeTint | kMaterialPatchy) },
    { BlockTile::Brick, detail::bricks(0x92493a, 0xb1634e, 0xb3a798) },
    { BlockTile::Moss, detail::meadow(0x515e38, 0x75854f, 0.4f) },
    { BlockTile::Water, detail::withRelief(detail::smooth(0x2d59cb, 0x5c8cf0, 0.08f), 0.0f) },
    { BlockTile::Snow, detail::withRelief(detail::smooth(0xe4ecf6, 0xf6f9fd, 0.75f, 0.05f), 0.06f) },
    { BlockTile::Clay, detail::withRelief(detail::smooth(0x98a2b0, 0xa9b2bf, 0.78f, 0.08f), 0.05f) },
    { BlockTile::AutumnLeaves, detail::leaves(0x9c4a22, 0xcf8238, 0.20f) },
    { BlockTile::PineLeaves, detail::leaves(0x32492d, 0x4d6b43, 0.16f, kMaterialPatchy) },
    { BlockTile::DarkStone, detail::speckle(0x36383f, 0x54575f, 0.25f, 0x2b2c32, 0.05f) },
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
    { BlockTile::PineBark, detail::bark(0x4b3c2d, 0x6a543e, 0x2c2118, 0.22f) },
    { BlockTile::Cobblestone,
      { .base0 = rgb(0x73716f),
        .base1 = rgb(0x969390),
        .accent = rgb(0x4d4c47),
        .detail = rgb(0x4d4c47),
        .relief = 0.45f,
        .variation = 0.3f,
        .param = 5.0f,
        .pattern = MaterialPattern::Cobble } },
    { BlockTile::Granite, detail::speckle(0x8a5a4a, 0xa87664, 0.25f, 0x6b4438, 0.06f) },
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
    { BlockTile::Bedrock, detail::withRelief(detail::speckle(0x24252a, 0x43444c, 0.4f, 0x18181c, 0.10f), 0.6f) },
    { BlockTile::Gravel,
      { .base0 = rgb(0x6f6962),
        .base1 = rgb(0xa89f94),
        .accent = rgb(0x544f49),
        .detail = rgb(0x544f49),
        .roughness = 0.95f,
        .relief = 0.35f,
        .variation = 0.35f,
        .param = 3.4f,
        .pattern = MaterialPattern::Cobble } },
    { BlockTile::Sandstone,
      detail::withRelief(detail::withPattern(detail::speckle(0xd6b985, 0xe8d09c, 0.15f), MaterialPattern::Strata, 0.0f), 0.12f) },
    { BlockTile::RedSand, detail::withRelief(detail::withRoughness(detail::speckle(0xb2632f, 0xca7c42, 0.18f), 0.95f), 0.08f) },
    { BlockTile::Terracotta, detail::withRelief(detail::smooth(0x8f5b44, 0x9f6a51, 0.92f, 0.08f), 0.05f) },
    { BlockTile::TerracottaOrange, detail::withRelief(detail::smooth(0x9a5226, 0xac622f, 0.92f, 0.08f), 0.05f) },
    { BlockTile::TerracottaYellow, detail::withRelief(detail::smooth(0xaa7f2e, 0xbf9240, 0.92f, 0.08f), 0.05f) },
    { BlockTile::TerracottaWhite, detail::withRelief(detail::smooth(0xc4a896, 0xd6bcab, 0.92f, 0.08f), 0.05f) },
    { BlockTile::TerracottaRed, detail::withRelief(detail::smooth(0x883b2e, 0x9a4a3a, 0.92f, 0.08f), 0.05f) },
    { BlockTile::TerracottaBrown, detail::withRelief(detail::smooth(0x4c3526, 0x5b4130, 0.92f, 0.08f), 0.05f) },
    { BlockTile::Ice, detail::withRelief(detail::smooth(0x8fb4e8, 0xaecbf2, 0.12f, 0.3f), 0.0f) },
    { BlockTile::PackedIce, detail::smooth(0x7aa0dd, 0x99bbea, 0.28f, 0.3f) },
    { BlockTile::PodzolTop, detail::speckle(0x4b3a1c, 0x6d5530, 0.35f, 0x84683a, 0.07f) },
    { BlockTile::PodzolSide, detail::sideStrip(detail::kDirtLow, detail::kDirtHigh, 0x55421f, 0x6d5530, 0.0f, 0) },
    { BlockTile::Mud, detail::withRelief(detail::smooth(0x3e3632, 0x524842, 0.45f, 0.15f), 0.06f) },
    { BlockTile::CactusSide, detail::withRelief(detail::speckle(0x2f6a34, 0x4b8a4a, 0.2f, 0xd9dfae, 0.04f), 0.3f) },
    { BlockTile::CactusTop, detail::rings(0x3a7a3e, 0x539455, 0x275a2c) },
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
    { BlockTile::CherryLeaves, detail::leaves(0xd193ae, 0xf0c8da, 0.22f) },
    { BlockTile::CherryBark, detail::bark(0x5c3f4b, 0x7d5a69, 0x3a2430, 0.18f) },
    { BlockTile::Diorite, detail::speckle(0xbab8b3, 0xd4d2cc, 0.2f, 0x97958f, 0.08f) },
    { BlockTile::Andesite, detail::speckle(0x757873, 0x8c8f89, 0.22f, 0x646762, 0.06f) },
    { BlockTile::Tuff, detail::speckle(0x5a5f50, 0x737866, 0.28f, 0x474b3e, 0.06f) },
    { BlockTile::DryGrassTop, detail::meadow(0x7f8247, 0xa5a566, 0.35f) },
    { BlockTile::DryGrassSide, detail::sideStrip(detail::kDirtLow, detail::kDirtHigh, 0x7f8247, 0xa5a566, 0.0f, kMaterialBiomeTint) },
    { BlockTile::CoalOre, detail::ore(detail::kStoneLow, detail::kStoneHigh, 0x1c1c20, 0x34343b, 0.75f, 0.5f, 0.0f) },
    { BlockTile::IronOre, detail::ore(detail::kStoneLow, detail::kStoneHigh, 0xb58d72, 0xdcbba2, 0.75f, 0.45f, 0.4f) },
    { BlockTile::CopperOre, detail::ore(detail::kStoneLow, detail::kStoneHigh, 0x4f9d86, 0xd98a5c, 0.75f, 0.42f, 0.6f) },
    { BlockTile::GoldOre, detail::ore(detail::kStoneLow, detail::kStoneHigh, 0xc9921f, 0xf6d257, 0.75f, 0.32f, 0.85f) },
    { BlockTile::DiamondOre, detail::ore(detail::kStoneLow, detail::kStoneHigh, 0x3fc3c4, 0xa8f4ee, 0.75f, 0.12f, 0.1f, 0.10f) },
    { BlockTile::LapisOre, detail::ore(detail::kStoneLow, detail::kStoneHigh, 0x2b489e, 0x5f80dd, 0.75f, 0.45f, 0.0f) },
    { BlockTile::RedstoneOre, detail::ore(detail::kStoneLow, detail::kStoneHigh, 0x9c1f1c, 0xf0493a, 0.75f, 0.4f, 0.0f, 0.45f) },
    { BlockTile::DeepCoalOre, detail::ore(detail::kSlateLow, detail::kSlateHigh, 0x141418, 0x26262c, 0.75f, 0.5f, 0.0f) },
    { BlockTile::DeepIronOre, detail::ore(detail::kSlateLow, detail::kSlateHigh, 0xb58d72, 0xdcbba2, 0.75f, 0.45f, 0.4f) },
    { BlockTile::DeepCopperOre, detail::ore(detail::kSlateLow, detail::kSlateHigh, 0x4f9d86, 0xd98a5c, 0.75f, 0.42f, 0.6f) },
    { BlockTile::DeepGoldOre, detail::ore(detail::kSlateLow, detail::kSlateHigh, 0xc9921f, 0xf6d257, 0.75f, 0.32f, 0.85f) },
    { BlockTile::DeepDiamondOre, detail::ore(detail::kSlateLow, detail::kSlateHigh, 0x3fc3c4, 0xa8f4ee, 0.75f, 0.12f, 0.1f, 0.10f) },
    { BlockTile::DeepLapisOre, detail::ore(detail::kSlateLow, detail::kSlateHigh, 0x2b489e, 0x5f80dd, 0.75f, 0.45f, 0.0f) },
    { BlockTile::DeepRedstoneOre, detail::ore(detail::kSlateLow, detail::kSlateHigh, 0x9c1f1c, 0xf0493a, 0.75f, 0.4f, 0.0f, 0.45f) },
    { BlockTile::DarkOakLeaves, detail::leaves(0x344f2c, 0x526f45, 0.18f, kMaterialBiomeTint | kMaterialPatchy) },
    { BlockTile::DarkOakBark, detail::bark(0x3f2f20, 0x5a4430, 0x251a10, 0.20f) },
    { BlockTile::Calcite, detail::withRelief(detail::smooth(0xd6d9d8, 0xe8ebea, 0.8f, 0.06f), 0.06f) },
    { BlockTile::Deepslate, detail::kDeepslate },
    { BlockTile::CoarseDirt, detail::speckle(0x563a27, 0x745139, 0.3f, 0x85796c, 0.09f) },
    { BlockTile::OakPlanks, detail::planks(0xa67a48, 0xbf9460, 0x5e4026) },
    { BlockTile::DarkOakPlanks, detail::planks(0x553520, 0x6d4830, 0x2e1b0f) },
    { BlockTile::SnowyGrass,
      detail::withRelief(detail::sideStrip(detail::kDirtLow, detail::kDirtHigh, 0xe8eff8, 0xf8fbfe, 2.0f, 0), 0.25f) },
    { BlockTile::AetherCrystalOre, detail::ore(0x26364a, 0x36495f, 0x23b6dd, 0x9cf4ff, 0.75f, 0.15f, 0.1f, 1.3f) },
    { BlockTile::ShortGrass, detail::plant(0x56753c, 0x80a05a) },
    { BlockTile::TallGrass, detail::plant(0x527038, 0x7c9c56) },
    { BlockTile::Fern, detail::plant(0x3f6a34, 0x648f4e) },
    { BlockTile::Dandelion, detail::plant(0x4f7034, 0x6f9450, 0xfce63a, 0xd8b010) },
    { BlockTile::Poppy, detail::plant(0x4f7034, 0x6f9450, 0xd8281e, 0x1a1010) },
    { BlockTile::Cornflower, detail::plant(0x4f7034, 0x6f9450, 0x4a7ae8, 0x9ab4fa) },
    { BlockTile::OxeyeDaisy, detail::plant(0x4f7034, 0x6f9450, 0xf4f4f0, 0xf0c820) },
    { BlockTile::Allium, detail::plant(0x4f7034, 0x6f9450, 0xb060d8, 0x8a40b8) },
    { BlockTile::PinkTulip, detail::plant(0x4f7034, 0x6f9450, 0xf090b8, 0xd06090) },
    { BlockTile::DeadBush, detail::plant(0x74573c, 0x937250, 0, 0, 0) },
    { BlockTile::RedMushroom, detail::plant(0xd9d0b4, 0xbfb496, 0xd03a30, 0xf4f0e0, 0) },
    { BlockTile::BrownMushroom, detail::plant(0xd9d0b4, 0xbfb496, 0x8a5a34, 0xc9a880, 0) },
    { BlockTile::SugarCane, detail::plant(0x6a9444, 0x90b868, 0x4c7432) },
    { BlockTile::Bush, detail::plant(0x36592a, 0x55773f) },
    { BlockTile::Heather, detail::plant(0x4a6a34, 0x6a8550, 0x9f78b8, 0xc096d4) },
    { BlockTile::WheatSprout, detail::plant(0x5d8a34, 0x7fae4a, 0, 0, 0) },
    { BlockTile::WheatGrowing, detail::plant(0x7f9a3c, 0xa3b856, 0, 0, 0) },
    { BlockTile::WheatRipe, detail::plant(0xb79a45, 0x9c8238, 0xd9b45a, 0xf0d488, 0) },
    { BlockTile::Sapling, detail::plant(0x4f7d38, 0x6f9e50, 0x6b4a2c, 0x8a6440, 0) },
    { BlockTile::AvatarSkin, detail::avatar(AvatarKind::Skin, 0xd9a07c, 0xe8b894, 0xc98a68, 0xb97a5a, 0.62f, 0.22f, 0.25f) },
    { BlockTile::AvatarFace, detail::avatar(AvatarKind::Face, 0xd9a07c, 0xe8b894, 0x4a2c16, 0x3a78c8, 0.58f, 0.30f, 0.25f) },
    { BlockTile::AvatarHair, detail::avatar(AvatarKind::Hair, 0x3a2412, 0x5e3a1c, 0x2a190c, 0x7a4e28, 0.46f, 0.55f, 0.55f) },
    { BlockTile::AvatarHairSide, detail::avatar(AvatarKind::HairSide, 0x3a2412, 0x5e3a1c, 0xd9a07c, 0xe8b894, 0.50f, 0.50f, 0.55f) },
    { BlockTile::AvatarShirt, detail::avatar(AvatarKind::Shirt, 0x8f4a28, 0xa85c34, 0x633018, 0xcc8852, 0.88f, 0.34f, 0.30f) },
    { BlockTile::AvatarPants, detail::avatar(AvatarKind::Pants, 0x3a4046, 0x4b525a, 0x272c31, 0x68717a, 0.90f, 0.34f, 0.30f) },
    { BlockTile::AvatarShoe, detail::avatar(AvatarKind::Shoe, 0x4a3426, 0x5e4432, 0x20150f, 0x8a6a4a, 0.70f, 0.30f, 0.40f) },
} };

inline constexpr std::array<std::uint32_t, kColorCount> kConcreteColors{ 0xcfd5d6, 0xe06101, 0xa9309f, 0x2389c7, 0xf1af15, 0x5ea918,
                                                                         0xd5658f, 0x373a3e, 0x7d7d73, 0x157788, 0x64209c, 0x2c2e8f,
                                                                         0x603b1f, 0x495b24, 0x8e2121, 0x080a0f };
inline constexpr std::array<std::uint32_t, kColorCount> kWoolColors{ 0xe9ecec, 0xf07613, 0xbd44b3, 0x3aafd9, 0xf8c527, 0x70b919,
                                                                     0xed8dac, 0x3e4447, 0x8e8e86, 0x158991, 0x792aac, 0x35399d,
                                                                     0x724728, 0x546d1b, 0xa12722, 0x141519 };
inline constexpr std::array<std::uint32_t, kColorCount> kPaintedColors{ 0xd1b2a1, 0xa15325, 0x95576c, 0x716c89, 0xba8524, 0x677535,
                                                                        0xa14e4e, 0x392a23, 0x876b62, 0x575b5b, 0x764656, 0x4a3b5b,
                                                                        0x4d3323, 0x4c532a, 0x8f3d2e, 0x251710 };

inline constexpr std::size_t kNewEntryCount = kBlockTileCount - (kLastAvatarTile + 1);
inline constexpr std::size_t kTrailingEntryCount = 32;

inline constexpr std::array<detail::MaterialEntry, kNewEntryCount - 3 * kColorCount - kTrailingEntryCount> kBuildingEntries{ {
    { BlockTile::BirchPlanks, detail::planks(0xceb485, 0xe3cea3, 0x8d7f54) },
    { BlockTile::SprucePlanks, detail::planks(0x725234, 0x8b6845, 0x3e2b1a) },
    { BlockTile::CherryPlanks, detail::planks(0xd9a79c, 0xebc2b8, 0x9c6f66) },
    { BlockTile::JunglePlanks, detail::planks(0xa27553, 0xbb8f6b, 0x60432b) },
    { BlockTile::AcaciaPlanks, detail::planks(0xae5f38, 0xc87a4e, 0x67351d) },
    { BlockTile::JungleBark, detail::bark(0x5a4a2c, 0x76623e, 0x352a16, 0.20f) },
    { BlockTile::AcaciaBark, detail::bark(0x66615a, 0x807a72, 0x3f3b36, 0.17f) },
    { BlockTile::JungleEnd, detail::rings(0xa27553, 0xbb8f6b, 0x54432a) },
    { BlockTile::AcaciaEnd, detail::rings(0xae5f38, 0xc87a4e, 0x5c5650) },
    { BlockTile::StrippedOak, detail::stripped(0xad8652, 0xc49d68) },
    { BlockTile::StrippedBirch, detail::stripped(0xceb485, 0xdfca9d) },
    { BlockTile::StrippedSpruce, detail::stripped(0x745838, 0x8a6c48) },
    { BlockTile::StrippedCherry, detail::stripped(0xc4928a, 0xd8a9a1) },
    { BlockTile::StrippedDarkOak, detail::stripped(0x523a26, 0x654a32) },
    { BlockTile::StrippedJungle, detail::stripped(0xa87c55, 0xbe936b) },
    { BlockTile::StrippedAcacia, detail::stripped(0xa65a35, 0xbf7049) },
    { BlockTile::StoneBricks, detail::bricks(0x7a7876, 0x928f8c, 0x5f5d5b) },
    { BlockTile::MossyStoneBricks, detail::bricks(0x70726a, 0x888a80, 0x545a4a, BrickStyle::Bricks, 0.20f, 0x5d7a3a) },
    { BlockTile::CrackedStoneBricks, detail::bricks(0x767371, 0x8d8a87, 0x5a5856, BrickStyle::Bricks, 0.12f, 0x4b4a46) },
    { BlockTile::ChiseledStoneBricks, detail::framed(0x7e7b79, 0x94918e, 0x625f5d, 0x625f5d, 2.0f, 0.85f) },
    { BlockTile::SmoothStone, detail::panel(0x8f8f8d, 0x9d9d9a, 0x7c7c7a, PanelStyle::Polished, 0.75f) },
    { BlockTile::PolishedGranite, detail::panel(0x945f4e, 0xa7715f, 0x7a4b3d, PanelStyle::Polished, 0.45f) },
    { BlockTile::PolishedDiorite, detail::panel(0xc6c4bf, 0xd6d4cf, 0xaaa8a3, PanelStyle::Polished, 0.45f) },
    { BlockTile::PolishedAndesite, detail::panel(0x7f827d, 0x90938d, 0x696c67, PanelStyle::Polished, 0.45f) },
    { BlockTile::MossyCobblestone,
      { .base0 = rgb(0x687058),
        .base1 = rgb(0x88917a),
        .accent = rgb(0x4a5f30),
        .detail = rgb(0x4a5f30),
        .relief = 0.42f,
        .variation = 0.35f,
        .param = 5.0f,
        .pattern = MaterialPattern::Cobble } },
    { BlockTile::DeepslateBricks, detail::bricks(0x3d4049, 0x51555f, 0x2a2c33) },
    { BlockTile::DeepslateTiles, detail::bricks(0x383b43, 0x4a4e58, 0x26282e, BrickStyle::Tiles) },
    { BlockTile::PolishedDeepslate, detail::panel(0x3e4149, 0x4d515b, 0x2c2e35, PanelStyle::Polished, 0.5f) },
    { BlockTile::CobbledDeepslate,
      { .base0 = rgb(0x3a3c45),
        .base1 = rgb(0x555963),
        .accent = rgb(0x24262b),
        .detail = rgb(0x24262b),
        .relief = 0.42f,
        .variation = 0.3f,
        .param = 4.5f,
        .pattern = MaterialPattern::Cobble } },
    { BlockTile::MudBricks, detail::bricks(0x846650, 0x9b7d66, 0x5f4939) },
    { BlockTile::CutSandstone, detail::panel(0xd8bb86, 0xe9d19d, 0xba9c69, PanelStyle::Cut, 0.85f) },
    { BlockTile::SmoothSandstone, detail::smooth(0xe0c691, 0xecd6a6, 0.85f, 0.04f) },
    { BlockTile::RedSandstone,
      detail::withRelief(detail::withPattern(detail::speckle(0xb1642f, 0xc87d43, 0.15f), MaterialPattern::Strata, 0.0f), 0.12f) },
    { BlockTile::QuartzBlock, detail::panel(0xe9e5dd, 0xf4f1ea, 0xcfcac0, PanelStyle::Polished, 0.5f) },
    { BlockTile::QuartzBricks, detail::bricks(0xe3dfd6, 0xf0ece4, 0xc3beb3) },
    { BlockTile::Plaster, detail::smooth(0xe4dac4, 0xefe7d5, 0.92f, 0.05f) },
    { BlockTile::PlasterTimber, detail::framed(0xe4dac4, 0xefe7d5, 0x553c28, 0x6d4f37, 0.0f, 0.9f) },
    { BlockTile::PlasterCross, detail::framed(0xe4dac4, 0xefe7d5, 0x553c28, 0x6d4f37, 1.0f, 0.9f) },
    { BlockTile::RoofSlate, detail::bricks(0x505a68, 0x667282, 0x2f353f, BrickStyle::Shingles) },
    { BlockTile::RoofClay, detail::bricks(0xa14a33, 0xbd6446, 0x5f2719, BrickStyle::Shingles) },
    { BlockTile::RoofBrown, detail::bricks(0x6f503a, 0x8a6749, 0x3c2a1c, BrickStyle::Shingles) },
    { BlockTile::IronBlock, detail::metal(0xd0d0d0, 0xe6e6e6, 0.35f, 0.9f) },
    { BlockTile::GoldBlock, detail::metal(0xe2ac34, 0xf4cb5e, 0.3f, 0.95f) },
    { BlockTile::CopperBlock, detail::metal(0xc26a45, 0xd8825a, 0.4f, 0.9f) },
    { BlockTile::CutCopper, detail::bricks(0xbb7050, 0xd08a68, 0x8f5138, BrickStyle::Tiles) },
    { BlockTile::DiamondBlock, detail::metal(0x5ee0d8, 0x8af0ea, 0.2f, 0.25f) },
    { BlockTile::LapisBlock, detail::panel(0x2d4da6, 0x426ac6, 0x223c86, PanelStyle::Cut, 0.4f) },
    { BlockTile::CoalBlock, detail::withRelief(detail::speckle(0x1d1d21, 0x303037, 0.3f, 0x121215, 0.06f), 0.35f) },
    { BlockTile::Bookshelf,
      { .base0 = rgb(0xa8662f),
        .base1 = rgb(0xc9864a),
        .accent = rgb(0x7c3a30),
        .detail = rgb(0x35564e),
        .roughness = 0.85f,
        .bevel = 0.0f,
        .relief = 0.4f,
        .variation = 0.6f,
        .pattern = MaterialPattern::Books } },
    { BlockTile::HayBaleSide, detail::weave(0xcfa349, 0xe3bd68, 0x8a5a2a, WeaveStyle::Straw, 0.35f) },
    { BlockTile::HayBaleTop, detail::rings(0xd4aa50, 0xe5c06c, 0xa07f34) },
    { BlockTile::SeaLantern,
      { .base0 = rgb(0x8fd0c8),
        .base1 = rgb(0xdaf6f0),
        .accent = rgb(0xffffff),
        .detail = rgb(0xbff0ea),
        .roughness = 0.35f,
        .featureRoughness = 0.3f,
        .emissive = 1.1f,
        .relief = 0.5f,
        .variation = 0.7f,
        .param = 0.2f,
        .flags = kMaterialGlowsEverywhere } },
    { BlockTile::Glass, detail::glass(0x9fc7d6, 0xeaf8fc) },
    { BlockTile::Ladder,
      { .base0 = rgb(0x8a6a3a),
        .base1 = rgb(0xa5824a),
        .accent = rgb(0x5a4224),
        .detail = rgb(0x5a4224),
        .roughness = 0.9f,
        .bevel = 0.0f,
        .relief = 0.2f,
        .variation = 0.5f,
        .pattern = MaterialPattern::Ladder,
        .flags = kMaterialCutout } },
    { BlockTile::Torch,
      { .base0 = rgb(0x6a4a2a),
        .base1 = rgb(0x8a6a3a),
        .accent = rgb(0xffa21c),
        .detail = rgb(0xfff2b0),
        .roughness = 0.9f,
        .emissive = 1.6f,
        .bevel = 0.0f,
        .relief = 0.15f,
        .variation = 0.4f,
        .param = 0.0f,
        .pattern = MaterialPattern::Torch } },
    { BlockTile::WallTorch,
      { .base0 = rgb(0x6a4a2a),
        .base1 = rgb(0x8a6a3a),
        .accent = rgb(0xffa21c),
        .detail = rgb(0xfff2b0),
        .roughness = 0.9f,
        .emissive = 1.6f,
        .bevel = 0.0f,
        .relief = 0.15f,
        .variation = 0.4f,
        .param = 3.0f,
        .pattern = MaterialPattern::Torch } },
    { BlockTile::DoorOakLower, detail::door(0xa8662f, 0xc9864a, 0x8a5224, 0x5c3219, 0.0f) },
    { BlockTile::DoorOakUpper, detail::door(0xa8662f, 0xc9864a, 0x8a5224, 0x5c3219, 1.0f) },
    { BlockTile::DoorBirchLower, detail::door(0xc8b77a, 0xe0d29a, 0xa8964f, 0x8a7a48, 0.0f) },
    { BlockTile::DoorBirchUpper, detail::door(0xc8b77a, 0xe0d29a, 0xa8964f, 0x8a7a48, 1.0f) },
    { BlockTile::DoorSpruceLower, detail::door(0x6e4c2c, 0x8a643a, 0x573a1f, 0x3a2814, 0.0f) },
    { BlockTile::DoorSpruceUpper, detail::door(0x6e4c2c, 0x8a643a, 0x573a1f, 0x3a2814, 1.0f) },
    { BlockTile::DoorCherryLower, detail::door(0xe0a9a0, 0xf0c4b8, 0xc48b82, 0x9a6a62, 0.0f) },
    { BlockTile::DoorCherryUpper, detail::door(0xe0a9a0, 0xf0c4b8, 0xc48b82, 0x9a6a62, 1.0f) },
    { BlockTile::DoorDarkOakLower, detail::door(0x4e2815, 0x6a3a1e, 0x3a1c0e, 0x26120a, 0.0f) },
    { BlockTile::DoorDarkOakUpper, detail::door(0x4e2815, 0x6a3a1e, 0x3a1c0e, 0x26120a, 1.0f) },
    { BlockTile::DoorJungleLower, detail::door(0xa5744c, 0xc2926a, 0x865a36, 0x5e3d22, 0.0f) },
    { BlockTile::DoorJungleUpper, detail::door(0xa5744c, 0xc2926a, 0x865a36, 0x5e3d22, 1.0f) },
    { BlockTile::DoorAcaciaLower, detail::door(0xb85a2e, 0xd9743f, 0x974a24, 0x6a2e14, 0.0f) },
    { BlockTile::DoorAcaciaUpper, detail::door(0xb85a2e, 0xd9743f, 0x974a24, 0x6a2e14, 1.0f) },
} };

inline constexpr std::array<detail::MaterialEntry, kBlockTileCount> kMaterialEntries = [] {
    std::array<detail::MaterialEntry, kBlockTileCount> entries{};
    std::size_t index = 0;
    for (const detail::MaterialEntry& entry : kLegacyEntries)
        entries[index++] = entry;
    for (const detail::MaterialEntry& entry : kBuildingEntries)
        entries[index++] = entry;
    for (std::uint32_t color = 0; color < kColorCount; ++color)
        entries[index++] = { static_cast<BlockTile>(static_cast<std::uint32_t>(BlockTile::ConcreteWhite) + color),
                             detail::smooth(detail::scaleHex(kConcreteColors[color], 0.97f),
                                            detail::scaleHex(kConcreteColors[color], 1.03f), 0.8f, 0.03f) };
    for (std::uint32_t color = 0; color < kColorCount; ++color)
        entries[index++] = { static_cast<BlockTile>(static_cast<std::uint32_t>(BlockTile::WoolWhite) + color),
                             detail::weave(detail::scaleHex(kWoolColors[color], 0.94f), detail::scaleHex(kWoolColors[color], 1.05f),
                                           kWoolColors[color], WeaveStyle::Knit, 0.16f) };
    for (std::uint32_t color = 0; color < kColorCount; ++color)
        entries[index++] = { static_cast<BlockTile>(static_cast<std::uint32_t>(BlockTile::DyedWhite) + color),
                             detail::withRelief(detail::smooth(detail::scaleHex(kPaintedColors[color], 0.94f),
                                                               detail::scaleHex(kPaintedColors[color], 1.06f), 0.92f, 0.08f),
                                                0.05f) };
    entries[index++] = { BlockTile::Lantern, detail::lantern(0.0f) };
    entries[index++] = { BlockTile::LanternHanging, detail::lantern(3.0f) };
    entries[index++] = { BlockTile::Chest, detail::chest() };
    entries[index++] = { BlockTile::BirchEnd, detail::rings(0xceb485, 0xe3cea3, 0xd8d4c8) };
    entries[index++] = { BlockTile::PineEnd, detail::rings(0x725234, 0x8b6845, 0x3f3022) };
    entries[index++] = { BlockTile::CherryEnd, detail::rings(0xd9a79c, 0xebc2b8, 0x5a3a48) };
    entries[index++] = { BlockTile::DarkOakEnd, detail::rings(0x553520, 0x6d4830, 0x2f2013) };
    using detail::hide;
    using detail::workshop;
    entries[index++] = { BlockTile::CraftingTop, workshop(WorkshopKind::TableTop, 0xa67a48, 0xc49a66, 0x5a3a20, 0x8a6236, 0.78f, 0.35f) };
    entries[index++] = { BlockTile::CraftingSide, workshop(WorkshopKind::TableSide, 0xa67a48, 0xbf9460, 0x5a3a20, 0x9aa0a8, 0.82f, 0.4f) };
    entries[index++] = { BlockTile::FurnaceFront,
                         workshop(WorkshopKind::FurnaceCold, 0x757873, 0x8c8f89, 0x3b3c3c, 0x111112, 0.88f, 0.6f) };
    entries[index++] = { BlockTile::FurnaceLit,
                         workshop(WorkshopKind::FurnaceLit, 0x757873, 0x8c8f89, 0x3b3c3c, 0xff8a24, 0.88f, 0.6f, 2.6f) };
    entries[index++] = { BlockTile::BedHead, workshop(WorkshopKind::BedHead, 0xdedcd2, 0xf0eee6, 0xa02c2a, 0xc8c4b8, 0.95f, 0.25f) };
    entries[index++] = { BlockTile::BedFoot, workshop(WorkshopKind::BedFoot, 0x92262a, 0xb03436, 0x741c22, 0xd8b04a, 0.95f, 0.25f) };
    entries[index++] = { BlockTile::BedSide, workshop(WorkshopKind::BedSide, 0xa67a48, 0xbf9460, 0xa02c2a, 0xe4e0d4, 0.9f, 0.25f) };
    entries[index++] = { BlockTile::Farmland, workshop(WorkshopKind::Farmland, 0x4a3020, 0x65452f, 0x33200f, 0x7a573c, 0.95f, 0.75f) };
    entries[index++] = { BlockTile::RottenSkin, hide(0x56714a, 0x6d8a5c, 0x47583a, 0.14f, 0.8f, 0.18f) };
    entries[index++] = { BlockTile::RottenCloth, hide(0x434a50, 0x565f66, 0x36322c, 0.14f, 0.95f, 0.22f) };
    entries[index++] = { BlockTile::Bone, hide(0xc8c0a8, 0xe2dcc8, 0x9c9278, 0.10f, 0.6f, 0.16f) };
    entries[index++] = { BlockTile::SpiderHide, hide(0x1d1a1c, 0x322c2e, 0x4a3a34, 0.12f, 0.7f, 0.34f) };
    entries[index++] = { BlockTile::PigSkin, hide(0xd8938a, 0xe9aca2, 0xc07a72, 0.08f, 0.7f, 0.10f) };
    entries[index++] = { BlockTile::CowHide, workshop(WorkshopKind::Runes, 0x3a2a20, 0x4e3a2c, 0xe2dcd0, 0xf0ebe0, 0.88f, 0.14f) };
    entries[index++] = { BlockTile::DeerFur, hide(0x8a5c36, 0xa87446, 0xd8c09c, 0.05f, 0.9f, 0.18f) };
    entries[index++] = { BlockTile::WolfFur, hide(0x6c6a68, 0x8c8986, 0x4a4846, 0.14f, 0.92f, 0.26f) };
    entries[index++] = { BlockTile::SheepSkin, hide(0xb09a86, 0xc8b29c, 0x94806c, 0.06f, 0.8f, 0.10f) };
    entries[index++] = { BlockTile::Leather, hide(0x6e4426, 0x8a5a34, 0x573418, 0.08f, 0.66f, 0.10f) };
    entries[index++] = { BlockTile::EyeRed, detail::glowing(0xc01408, 0xff3a1c, 1.7f) };
    entries[index++] = { BlockTile::EyeCold, detail::glowing(0x1fa8ee, 0x6fd8ff, 1.6f) };
    entries[index++] = { BlockTile::RawMeat, hide(0xb23a38, 0xd05a54, 0xeac0b4, 0.16f, 0.45f, 0.10f) };
    entries[index++] = { BlockTile::CookedMeat, hide(0x6b3a1e, 0x8c5230, 0x4a2410, 0.18f, 0.6f, 0.12f) };
    entries[index++] = { BlockTile::RuneStone, workshop(WorkshopKind::Runes, 0x2c3038, 0x3c424c, 0x1fa8ee, 0x6fd8ff, 0.55f, 0.35f, 1.0f) };
    entries[index++] = { BlockTile::ForgedSteel, detail::forged(0xb4bac2, 0xcdd3da, 0.34f, 0.92f) };
    entries[index++] = { BlockTile::ForgedGem, detail::forged(0x5ad6d0, 0x84ebe5, 0.18f, 0.25f) };
    return entries;
}();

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

enum class SurfaceDetail : std::uint8_t {
    None,
    Rock,
    Soil,
    Sand,
    Wood,
    Bark,
    Clay,
    Metal,
    Cloth,
    Grass,
    Snow,
    Hide,
    Polished,
    UprightWood,
};
inline constexpr std::uint32_t kSurfaceDetailShift = 8;

namespace detail {
constexpr bool within(BlockTile tile, BlockTile first, BlockTile last)
{
    return tile >= first && tile <= last;
}

constexpr SurfaceDetail plainDetail(BlockTile tile)
{
    switch (tile) {
        case BlockTile::Dirt:
        case BlockTile::CoarseDirt:
        case BlockTile::PodzolTop:
        case BlockTile::Mud:
            return SurfaceDetail::Soil;
        case BlockTile::Sand:
        case BlockTile::RedSand:
        case BlockTile::SmoothSandstone:
            return SurfaceDetail::Sand;
        case BlockTile::Snow:
            return SurfaceDetail::Snow;
        case BlockTile::Clay:
        case BlockTile::Plaster:
            return SurfaceDetail::Clay;
        case BlockTile::PackedIce:
            return SurfaceDetail::Polished;
        case BlockTile::Water:
        case BlockTile::Ice:
        case BlockTile::Glowstone:
        case BlockTile::SeaLantern:
        case BlockTile::EyeRed:
        case BlockTile::EyeCold:
            return SurfaceDetail::None;
        default:
            break;
    }
    if (within(tile, BlockTile::Terracotta, BlockTile::TerracottaBrown) ||
        within(tile, BlockTile::ConcreteWhite, BlockTile::ConcreteBlack) || within(tile, BlockTile::DyedWhite, BlockTile::DyedBlack))
        return SurfaceDetail::Clay;
    if (tile == BlockTile::ForgedSteel || tile == BlockTile::ForgedGem)
        return SurfaceDetail::Metal;
    if (tile >= BlockTile::RottenSkin || tile == BlockTile::CactusSide)
        return SurfaceDetail::Hide;
    return SurfaceDetail::Rock;
}

constexpr SurfaceDetail brickDetail(BlockTile tile)
{
    switch (tile) {
        case BlockTile::Brick:
        case BlockTile::MudBricks:
        case BlockTile::RoofClay:
            return SurfaceDetail::Clay;
        case BlockTile::QuartzBricks:
            return SurfaceDetail::Polished;
        case BlockTile::CutCopper:
            return SurfaceDetail::Metal;
        case BlockTile::RoofBrown:
            return SurfaceDetail::UprightWood;
        default:
            return SurfaceDetail::Rock;
    }
}

constexpr SurfaceDetail workshopDetail(BlockTile tile)
{
    switch (tile) {
        case BlockTile::CraftingTop:
        case BlockTile::CraftingSide:
        case BlockTile::BedSide:
            return SurfaceDetail::Wood;
        case BlockTile::BedHead:
        case BlockTile::BedFoot:
            return SurfaceDetail::Cloth;
        case BlockTile::Farmland:
            return SurfaceDetail::Soil;
        case BlockTile::CowHide:
            return SurfaceDetail::Hide;
        default:
            return SurfaceDetail::Rock;
    }
}

constexpr SurfaceDetail figureDetail(BlockTile tile)
{
    switch (tile) {
        case BlockTile::AvatarShirt:
        case BlockTile::AvatarPants:
            return SurfaceDetail::Cloth;
        case BlockTile::AvatarShoe:
            return SurfaceDetail::Hide;
        case BlockTile::AvatarHair:
        case BlockTile::AvatarHairSide:
            return SurfaceDetail::UprightWood;
        default:
            return SurfaceDetail::None;
    }
}
}

constexpr SurfaceDetail surfaceDetail(BlockTile tile)
{
    switch (material(tile).pattern) {
        case MaterialPattern::Speckle:
            return detail::plainDetail(tile);
        case MaterialPattern::Brick:
            return detail::brickDetail(tile);
        case MaterialPattern::Workshop:
            return detail::workshopDetail(tile);
        case MaterialPattern::Avatar:
            return detail::figureDetail(tile);
        case MaterialPattern::Planks:
        case MaterialPattern::Chest:
        case MaterialPattern::Books:
            return SurfaceDetail::Wood;
        case MaterialPattern::Door:
        case MaterialPattern::Ladder:
        case MaterialPattern::Torch:
            return SurfaceDetail::UprightWood;
        case MaterialPattern::LogSide:
        case MaterialPattern::Birch:
            return tile >= BlockTile::StrippedOak && tile <= BlockTile::StrippedAcacia ? SurfaceDetail::UprightWood : SurfaceDetail::Bark;
        case MaterialPattern::LogEnd:
            return SurfaceDetail::Clay;
        case MaterialPattern::GrassSide:
            return SurfaceDetail::Soil;
        case MaterialPattern::Strata:
            return SurfaceDetail::Sand;
        case MaterialPattern::Ore:
        case MaterialPattern::Cobble:
            return SurfaceDetail::Rock;
        case MaterialPattern::Turf:
            return SurfaceDetail::Grass;
        case MaterialPattern::Frame:
            return tile == BlockTile::ChiseledStoneBricks ? SurfaceDetail::Rock : SurfaceDetail::Clay;
        case MaterialPattern::Lantern:
            return SurfaceDetail::Metal;
        case MaterialPattern::Panel:
            if (material(tile).metallic > 0.2f)
                return SurfaceDetail::Metal;
            return tile == BlockTile::CutSandstone ? SurfaceDetail::Sand : SurfaceDetail::Polished;
        case MaterialPattern::Weave:
            return tile == BlockTile::HayBaleSide ? SurfaceDetail::UprightWood : SurfaceDetail::Cloth;
        default:
            return SurfaceDetail::None;
    }
}

constexpr float spriteCoverage(BlockTile tile)
{
    return static_cast<float>(plantSprite(tile).covered()) / static_cast<float>(kSpritePixels);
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
