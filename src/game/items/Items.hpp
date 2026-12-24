#pragma once

#include "engine/voxel/Blocks.hpp"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace Game {
using ItemId = std::uint16_t;
inline constexpr ItemId kNoItem = 0;
inline constexpr ItemId kFirstItem = 4096;

namespace Items {
enum : ItemId {
    Stick = kFirstItem,
    Coal,
    Charcoal,
    RawIron,
    IronIngot,
    RawGold,
    GoldIngot,
    RawCopper,
    CopperIngot,
    Diamond,
    Lapis,
    RedDust,
    AetherShard,
    Flint,
    Bone,
    String,
    Feather,
    Leather,
    Arrow,
    Bow,
    WheatGrain,
    Seeds,
    Bread,
    Apple,
    Berries,
    GoldenApple,
    RawBeef,
    CookedBeef,
    RawPork,
    CookedPork,
    RawMutton,
    CookedMutton,
    RawChicken,
    CookedChicken,
    RawVenison,
    CookedVenison,
    RottenFlesh,
    RecallCrystal,
    WardenHeart,
    WoodPickaxe,
    StonePickaxe,
    IronPickaxe,
    DiamondPickaxe,
    WoodAxe,
    StoneAxe,
    IronAxe,
    DiamondAxe,
    WoodShovel,
    StoneShovel,
    IronShovel,
    DiamondShovel,
    WoodSword,
    StoneSword,
    IronSword,
    DiamondSword,
    WoodHoe,
    StoneHoe,
    IronHoe,
    DiamondHoe,
    LeatherCap,
    LeatherTunic,
    LeatherPants,
    LeatherBoots,
    IronHelmet,
    IronChestplate,
    IronLeggings,
    IronBoots,
    DiamondHelmet,
    DiamondChestplate,
    DiamondLeggings,
    DiamondBoots,
    StoneDagger,
    IronDagger,
    DiamondDagger,
    StoneGreatsword,
    IronGreatsword,
    DiamondGreatsword,
    WoodShield,
    IronShield,
    AetherStaff,
    LastItem = AetherStaff,
};
}

inline constexpr std::size_t kItemCount = Items::LastItem - kFirstItem + 1;

enum class ToolKind : std::uint8_t { None, Pickaxe, Axe, Shovel, Sword, Hoe, Bow, Dagger, Greatsword, Staff, Shield };
enum class ArmorSlot : std::uint8_t { Head, Chest, Legs, Feet, None };
inline constexpr std::size_t kArmorSlots = 4;

enum class ItemLook : std::uint8_t {
    Rod,
    Lump,
    Ingot,
    Gem,
    Dust,
    Bone,
    Thread,
    Feather,
    Hide,
    Arrow,
    Bow,
    Grain,
    Seeds,
    Loaf,
    Apple,
    Berries,
    Meat,
    Drumstick,
    Crystal,
    Heart,
    Pickaxe,
    Axe,
    Shovel,
    Sword,
    Hoe,
    Helmet,
    Chestplate,
    Leggings,
    Boots,
    Dagger,
    Greatsword,
    Shield,
    Staff,
};

enum class Quality : std::uint8_t { Common, Fine, Superior, Masterwork };
inline constexpr std::size_t kQualities = 4;

struct ItemColors {
    std::uint32_t dark = 0;
    std::uint32_t middle = 0;
    std::uint32_t light = 0;
};

struct ItemDefinition {
    std::string_view key;
    std::string_view name;
    ItemLook look = ItemLook::Lump;
    ItemColors colors;
    Engine::Voxel::BlockTile surface = Engine::Voxel::BlockTile::OakPlanks;
    std::uint8_t maxStack = 64;
    ToolKind tool = ToolKind::None;
    std::uint8_t tier = 0;
    std::uint16_t durability = 0;
    float damage = 1.0f;
    float speed = 1.0f;
    std::uint8_t hunger = 0;
    float saturation = 0.0f;
    ArmorSlot armor = ArmorSlot::None;
    std::uint8_t protection = 0;
    float fuelSeconds = 0.0f;
};

struct ItemStack {
    ItemId id = kNoItem;
    std::uint8_t count = 0;
    std::uint16_t wear = 0;
    Quality quality = Quality::Common;

    bool empty() const noexcept { return id == kNoItem || count == 0; }
    friend bool operator==(const ItemStack&, const ItemStack&) = default;
};

constexpr bool isBlockItem(ItemId id) noexcept
{
    return id != kNoItem && id < kFirstItem;
}
constexpr bool isRealItem(ItemId id) noexcept
{
    return isBlockItem(id) ? id <= Engine::Voxel::Blocks::LastBlock : (id >= kFirstItem && id <= Items::LastItem);
}

const ItemDefinition& itemDefinition(ItemId id);
constexpr bool isBlade(ToolKind kind) noexcept
{
    return kind == ToolKind::Sword || kind == ToolKind::Dagger || kind == ToolKind::Greatsword;
}
constexpr bool strikes(ToolKind kind) noexcept
{
    return kind != ToolKind::None && kind != ToolKind::Bow && kind != ToolKind::Shield && kind != ToolKind::Staff;
}
bool hasQuality(ItemId id);
std::string_view qualityName(Quality quality) noexcept;
std::uint32_t qualityColor(Quality quality) noexcept;
std::string stackName(const ItemStack& stack);
int durabilityOf(const ItemStack& stack);
float damageOf(const ItemStack& stack);
int protectionOf(const ItemStack& stack);
std::uint8_t maxStackOf(ItemId id);
std::string itemName(ItemId id);
std::string_view itemKey(ItemId id);
std::optional<ItemId> findItem(std::string_view key);
float fuelSecondsOf(ItemId id);
bool sameKind(const ItemStack& a, const ItemStack& b) noexcept;
std::string titleCase(std::string_view key);
}
