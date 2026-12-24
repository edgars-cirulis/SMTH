#include "Mining.hpp"

#include "game/BlockSounds.hpp"
#include "game/Dice.hpp"

#include <algorithm>
#include <string>

namespace Game {
namespace {
namespace Blocks = Engine::Voxel::Blocks;
using Engine::Audio::SoundMaterial;
using Engine::Voxel::BlockId;
using Engine::Voxel::BlockShape;

constexpr std::uint8_t kStoneTier = 1;
constexpr std::uint8_t kIronTier = 2;

Toughness tough(float hardness, ToolKind tool, bool needsTool = false, std::uint8_t tier = 0)
{
    return { hardness, tool, tier, needsTool, false };
}

Toughness byMaterial(SoundMaterial material)
{
    switch (material) {
        case SoundMaterial::Wood:
            return tough(2.0f, ToolKind::Axe);
        case SoundMaterial::Soil:
            return tough(0.5f, ToolKind::Shovel);
        case SoundMaterial::Grass:
        case SoundMaterial::Gravel:
            return tough(0.6f, ToolKind::Shovel);
        case SoundMaterial::Sand:
            return tough(0.5f, ToolKind::Shovel);
        case SoundMaterial::Snow:
            return tough(0.3f, ToolKind::Shovel);
        case SoundMaterial::Leaves:
            return tough(0.2f, ToolKind::Sword);
        case SoundMaterial::Cloth:
            return tough(0.6f, ToolKind::None);
        case SoundMaterial::Glass:
            return tough(0.4f, ToolKind::Pickaxe);
        case SoundMaterial::Metal:
            return tough(4.5f, ToolKind::Pickaxe, true, kStoneTier);
        default:
            return tough(1.6f, ToolKind::Pickaxe, true);
    }
}

}

Toughness toughnessOf(BlockId id)
{
    const Engine::Voxel::BlockDefinition& block = Engine::Voxel::blockDefinition(id);
    if (id == Blocks::Bedrock || id == Blocks::Waystone || Engine::Voxel::isWater(id) || id == Blocks::Lava)
        return { .unbreakable = true };
    if (block.plant || block.shape == BlockShape::Torch)
        return tough(0.0f, ToolKind::None);
    switch (id) {
        case Blocks::CoalOre:
            return tough(2.6f, ToolKind::Pickaxe, true);
        case Blocks::DeepCoalOre:
            return tough(3.8f, ToolKind::Pickaxe, true);
        case Blocks::IronOre:
        case Blocks::CopperOre:
        case Blocks::LapisOre:
            return tough(3.0f, ToolKind::Pickaxe, true, kStoneTier);
        case Blocks::DeepIronOre:
        case Blocks::DeepCopperOre:
        case Blocks::DeepLapisOre:
            return tough(4.2f, ToolKind::Pickaxe, true, kStoneTier);
        case Blocks::GoldOre:
        case Blocks::DiamondOre:
        case Blocks::RedstoneOre:
            return tough(3.0f, ToolKind::Pickaxe, true, kIronTier);
        case Blocks::DeepGoldOre:
        case Blocks::DeepDiamondOre:
        case Blocks::DeepRedstoneOre:
        case Blocks::AetherCrystalOre:
            return tough(4.4f, ToolKind::Pickaxe, true, kIronTier);
        case Blocks::Deepslate:
            return tough(2.6f, ToolKind::Pickaxe, true);
        case Blocks::Cactus:
            return tough(0.4f, ToolKind::None);
        case Blocks::Moss:
            return tough(0.3f, ToolKind::Shovel);
        case Blocks::Ice:
        case Blocks::PackedIce:
            return tough(0.5f, ToolKind::Pickaxe);
        case Blocks::Glowstone:
            return tough(0.4f, ToolKind::Pickaxe);
        default:
            break;
    }
    if (Engine::Voxel::isFurnace(id))
        return tough(3.0f, ToolKind::Pickaxe, true);
    if (block.shape == BlockShape::Bed)
        return tough(0.4f, ToolKind::None);
    if (block.shape == BlockShape::Ladder || block.shape == BlockShape::Sign || block.shape == BlockShape::Banner)
        return tough(0.5f, ToolKind::Axe);
    if (block.shape == BlockShape::Carpet)
        return tough(0.1f, ToolKind::None);
    if (block.shape == BlockShape::Lantern)
        return tough(1.2f, ToolKind::Pickaxe);
    return byMaterial(soundMaterialOf(block.top));
}

bool harvests(const Toughness& toughness, ItemId held)
{
    if (!toughness.needsTool)
        return true;
    const ItemDefinition& tool = itemDefinition(held);
    return tool.tool == toughness.tool && tool.tier >= toughness.tier;
}

float secondsToBreak(BlockId id, const MiningConditions& conditions)
{
    const Toughness toughness = toughnessOf(id);
    if (toughness.unbreakable)
        return -1.0f;
    const ItemDefinition& tool = itemDefinition(conditions.held);
    const bool suited = toughness.tool != ToolKind::None && tool.tool == toughness.tool;
    float seconds = toughness.hardness * (harvests(toughness, conditions.held) ? 1.5f : 4.5f);
    if (suited)
        seconds /= tool.speed;
    if (conditions.underwater)
        seconds *= 3.0f;
    if (!conditions.grounded)
        seconds *= 2.0f;
    return seconds < 0.05f ? 0.0f : seconds;
}

Loot lootOf(BlockId id, ItemId held, std::uint32_t roll)
{
    using namespace Items;
    Loot loot;
    const auto drop = [&](ItemId item, int count = 1) {
        if (count > 0)
            loot.items.push_back({ item, static_cast<std::uint8_t>(count), 0 });
    };
    if (id == Engine::Voxel::Air || !harvests(toughnessOf(id), held))
        return loot;
    Dice dice(roll);
    const BlockId item = Engine::Voxel::itemOf(id);
    const std::string_view name = Engine::Voxel::blockDefinition(id).name;
    switch (item) {
        case Blocks::Stone:
            drop(Blocks::Cobblestone);
            return loot;
        case Blocks::Deepslate:
            drop(*findItem("cobbled_deepslate"));
            return loot;
        case Blocks::Grass:
        case Blocks::DryGrass:
        case Blocks::SnowyGrass:
        case Blocks::Podzol:
            drop(Blocks::Dirt);
            return loot;
        case Blocks::CoalOre:
        case Blocks::DeepCoalOre:
            drop(Coal, dice.between(1, 2));
            loot.experience = dice.between(0, 2);
            return loot;
        case Blocks::IronOre:
        case Blocks::DeepIronOre:
            drop(RawIron);
            return loot;
        case Blocks::CopperOre:
        case Blocks::DeepCopperOre:
            drop(RawCopper, dice.between(2, 4));
            return loot;
        case Blocks::GoldOre:
        case Blocks::DeepGoldOre:
            drop(RawGold);
            return loot;
        case Blocks::DiamondOre:
        case Blocks::DeepDiamondOre:
            drop(Diamond);
            loot.experience = dice.between(4, 8);
            return loot;
        case Blocks::LapisOre:
        case Blocks::DeepLapisOre:
            drop(Lapis, dice.between(3, 7));
            loot.experience = dice.between(2, 5);
            return loot;
        case Blocks::RedstoneOre:
        case Blocks::DeepRedstoneOre:
            drop(RedDust, dice.between(3, 5));
            loot.experience = dice.between(1, 5);
            return loot;
        case Blocks::AetherCrystalOre:
            drop(AetherShard, dice.between(1, 3));
            loot.experience = dice.between(3, 7);
            return loot;
        case Blocks::Gravel:
            drop(dice.unit() < 0.16f ? ItemId{ Flint } : ItemId{ Blocks::Gravel });
            return loot;
        case Blocks::ShortGrass:
        case Blocks::TallGrass:
        case Blocks::Fern:
            if (item == Blocks::Fern && dice.unit() < 0.35f)
                drop(Blocks::Fern);
            else if (dice.unit() < 0.20f)
                drop(Seeds);
            return loot;
        case Blocks::DeadBush:
            drop(Stick, dice.between(0, 2));
            return loot;
        case Blocks::Bush:
            drop(Berries, dice.between(1, 3));
            return loot;
        case Blocks::Wheat:
            if (id == Blocks::RipeWheat) {
                drop(WheatGrain, dice.between(1, 2));
                drop(Seeds, dice.between(1, 3));
            } else {
                drop(Seeds);
            }
            return loot;
        case Blocks::Farmland:
            drop(Blocks::Dirt);
            return loot;
        case Blocks::Ice:
        case Blocks::Glass:
        case Blocks::GlassPane:
            return loot;
        default:
            break;
    }
    if (name.ends_with("_leaves") || name == "leaves") {
        if (dice.unit() < 0.06f)
            drop(Blocks::Sapling);
        if (dice.unit() < 0.05f)
            drop(Stick, dice.between(1, 2));
        if (dice.unit() < (id == Blocks::Leaves || id == Blocks::DarkOakLeaves ? 0.05f : 0.01f))
            drop(Apple);
        return loot;
    }
    drop(item);
    return loot;
}

BlockId strippedLog(BlockId id)
{
    switch (id) {
        case Blocks::Wood:
            return *findItem("stripped_oak_log");
        case Blocks::BirchWood:
            return *findItem("stripped_birch_log");
        case Blocks::PineWood:
            return *findItem("stripped_spruce_log");
        case Blocks::CherryLog:
            return *findItem("stripped_cherry_log");
        case Blocks::DarkOakLog:
            return *findItem("stripped_dark_oak_log");
        default:
            break;
    }
    const std::string stripped = "stripped_" + std::string(Engine::Voxel::blockDefinition(id).name);
    return findItem(stripped).value_or(Engine::Voxel::Air);
}
}
