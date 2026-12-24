#include "Items.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <utility>

namespace Game {
namespace {
using Engine::Voxel::BlockTile;

constexpr ItemColors kOak{ 0x6b4a2a, 0x9a6f42, 0xc09460 };
constexpr ItemColors kRock{ 0x5a5c5c, 0x83868a, 0xaeb2b4 };
constexpr ItemColors kIron{ 0x7d828a, 0xc4c9d0, 0xf2f5f8 };
constexpr ItemColors kGold{ 0xa8761a, 0xe8b838, 0xfff0a0 };
constexpr ItemColors kCopper{ 0x8a4a2a, 0xc8764a, 0xf0b088 };
constexpr ItemColors kGem{ 0x1f8f96, 0x4ad4d2, 0xc8fffa };
constexpr ItemColors kTan{ 0x5c3820, 0x8a5a34, 0xb07c4c };

constexpr ItemDefinition material(std::string_view key, std::string_view name, ItemLook look, ItemColors colors, BlockTile surface)
{
    return { .key = key, .name = name, .look = look, .colors = colors, .surface = surface };
}

constexpr ItemDefinition fuel(ItemDefinition item, float seconds)
{
    item.fuelSeconds = seconds;
    return item;
}

constexpr ItemDefinition food(std::string_view key,
                              std::string_view name,
                              ItemLook look,
                              ItemColors colors,
                              BlockTile surface,
                              std::uint8_t hunger,
                              float saturation)
{
    ItemDefinition item = material(key, name, look, colors, surface);
    item.hunger = hunger;
    item.saturation = saturation;
    return item;
}

struct Tier {
    ItemColors colors;
    BlockTile surface;
    std::uint16_t durability;
    float speed;
    float damage;
};

constexpr std::array<Tier, 4> kTiers{ {
    { kOak, BlockTile::OakPlanks, 64, 2.0f, 0.0f },
    { kRock, BlockTile::Cobblestone, 140, 3.8f, 1.0f },
    { kIron, BlockTile::ForgedSteel, 320, 6.0f, 2.0f },
    { kGem, BlockTile::ForgedGem, 1300, 8.5f, 3.0f },
} };

constexpr ItemDefinition tool(std::string_view key, std::string_view name, ToolKind kind, ItemLook look, std::uint8_t tier, float damage)
{
    const Tier& grade = kTiers[tier];
    ItemDefinition item = material(key, name, look, grade.colors, grade.surface);
    item.maxStack = 1;
    item.tool = kind;
    item.tier = tier;
    item.durability = grade.durability;
    item.speed = grade.speed;
    item.damage = damage + grade.damage;
    if (tier == 0)
        item.fuelSeconds = 10.0f;
    return item;
}

constexpr ItemDefinition armor(std::string_view key,
                               std::string_view name,
                               ArmorSlot slot,
                               ItemColors colors,
                               BlockTile surface,
                               std::uint8_t protection,
                               std::uint16_t durability)
{
    constexpr std::array<ItemLook, kArmorSlots> looks{ ItemLook::Helmet, ItemLook::Chestplate, ItemLook::Leggings, ItemLook::Boots };
    ItemDefinition item = material(key, name, looks[static_cast<std::size_t>(slot)], colors, surface);
    item.maxStack = 1;
    item.armor = slot;
    item.protection = protection;
    item.durability = durability;
    return item;
}

constexpr ItemDefinition shield(std::string_view key,
                                std::string_view name,
                                ItemColors colors,
                                BlockTile surface,
                                std::uint8_t tier,
                                std::uint16_t durability)
{
    ItemDefinition item = material(key, name, ItemLook::Shield, colors, surface);
    item.maxStack = 1;
    item.tool = ToolKind::Shield;
    item.tier = tier;
    item.durability = durability;
    return item;
}

const std::array<ItemDefinition, kItemCount>& table()
{
    static const std::array<ItemDefinition, kItemCount> items = [] {
        const BlockTile leather = BlockTile::Leather;
        const BlockTile iron = BlockTile::ForgedSteel;
        const BlockTile gem = BlockTile::ForgedGem;
        ItemDefinition bow = material("bow", "Bow", ItemLook::Bow, kOak, BlockTile::DarkOakPlanks);
        bow.maxStack = 1;
        bow.tool = ToolKind::Bow;
        bow.durability = 260;
        ItemDefinition staff =
            material("aether_staff", "Aether Staff", ItemLook::Staff, { 0x1a6fa8, 0x3fc0f0, 0xd0f8ff }, BlockTile::EyeCold);
        staff.maxStack = 1;
        staff.tool = ToolKind::Staff;
        staff.tier = 2;
        staff.durability = 240;
        staff.damage = 6.0f;
        ItemDefinition recall =
            material("recall_crystal", "Recall Crystal", ItemLook::Crystal, { 0x1a6fa8, 0x3fc0f0, 0xd0f8ff }, BlockTile::EyeCold);
        recall.maxStack = 16;
        ItemDefinition heart =
            material("warden_heart", "Heart of the Warden", ItemLook::Heart, { 0x16557a, 0x3aa8dc, 0xb8f0ff }, BlockTile::RuneStone);
        heart.maxStack = 1;
        return std::array<ItemDefinition, kItemCount>{
            fuel(material("stick", "Stick", ItemLook::Rod, kOak, BlockTile::OakPlanks), 5.0f),
            fuel(material("coal", "Coal", ItemLook::Lump, { 0x34343c, 0x50505c, 0x868694 }, BlockTile::CoalBlock), 80.0f),
            fuel(material("charcoal", "Charcoal", ItemLook::Lump, { 0x3c322c, 0x5c4e46, 0x94847a }, BlockTile::CoalBlock), 80.0f),
            material("raw_iron", "Raw Iron", ItemLook::Lump, { 0x8a6450, 0xc09880, 0xe8cab4 }, BlockTile::Granite),
            material("iron_ingot", "Iron Ingot", ItemLook::Ingot, kIron, iron),
            material("raw_gold", "Raw Gold", ItemLook::Lump, { 0x9a6a14, 0xd8a028, 0xf8dc70 }, BlockTile::GoldBlock),
            material("gold_ingot", "Gold Ingot", ItemLook::Ingot, kGold, BlockTile::GoldBlock),
            material("raw_copper", "Raw Copper", ItemLook::Lump, { 0x6e4a34, 0xb4704a, 0x64b496 }, BlockTile::CopperBlock),
            material("copper_ingot", "Copper Ingot", ItemLook::Ingot, kCopper, BlockTile::CopperBlock),
            material("diamond", "Diamond", ItemLook::Gem, kGem, gem),
            material("lapis", "Lapis", ItemLook::Gem, { 0x1c3280, 0x3458c0, 0x88a8f8 }, BlockTile::LapisBlock),
            material("red_dust", "Red Dust", ItemLook::Dust, { 0x780e0c, 0xc8201a, 0xff7a68 }, BlockTile::ConcreteRed),
            material("aether_shard", "Aether Shard", ItemLook::Crystal, { 0x1c6e8c, 0x36c4e6, 0xc4f8ff }, BlockTile::EyeCold),
            material("flint", "Flint", ItemLook::Lump, { 0x1e2226, 0x3c444a, 0x76828a }, BlockTile::Deepslate),
            material("bone", "Bone", ItemLook::Bone, { 0xa89e84, 0xdcd4bc, 0xf8f4e6 }, BlockTile::Bone),
            material("string", "String", ItemLook::Thread, { 0xa8a8a8, 0xd8d8d8, 0xf8f8f8 }, BlockTile::WoolWhite),
            material("feather", "Feather", ItemLook::Feather, { 0xb0b4b8, 0xe0e4e8, 0xffffff }, BlockTile::WoolWhite),
            material("leather", "Leather", ItemLook::Hide, kTan, leather),
            material("arrow", "Arrow", ItemLook::Arrow, { 0x5a5c5c, 0xc4c9d0, 0xf0f0f0 }, BlockTile::OakPlanks),
            bow,
            material("wheat", "Wheat", ItemLook::Grain, { 0x9a7424, 0xd4aa44, 0xf6dc8c }, BlockTile::HayBaleSide),
            material("seeds", "Wheat Seeds", ItemLook::Seeds, { 0x4a6a24, 0x7e9c40, 0xb8cc74 }, BlockTile::Moss),
            food("bread", "Bread", ItemLook::Loaf, { 0x7a4818, 0xb87a34, 0xe4b468 }, BlockTile::DyedOrange, 5, 6.0f),
            food("apple", "Apple", ItemLook::Apple, { 0x8c1410, 0xd8281e, 0xff8a78 }, BlockTile::ConcreteRed, 4, 2.4f),
            food("berries", "Berries", ItemLook::Berries, { 0x6c1030, 0xb81e50, 0xf0789c }, BlockTile::ConcreteMagenta, 2, 0.8f),
            food("golden_apple", "Golden Apple", ItemLook::Apple, kGold, BlockTile::GoldBlock, 6, 12.0f),
            food("raw_beef", "Raw Beef", ItemLook::Meat, { 0x7c1c1c, 0xb83a36, 0xf0a898 }, BlockTile::RawMeat, 3, 1.8f),
            food("cooked_beef", "Steak", ItemLook::Meat, { 0x4a2412, 0x7e4a28, 0xb47c4c }, BlockTile::CookedMeat, 8, 12.8f),
            food("raw_pork", "Raw Pork", ItemLook::Meat, { 0xa84a4a, 0xe08884, 0xffc8c0 }, BlockTile::RawMeat, 3, 1.8f),
            food("cooked_pork", "Pork Chop", ItemLook::Meat, { 0x6a3c1c, 0xb0743c, 0xe4b478 }, BlockTile::CookedMeat, 8, 12.8f),
            food("raw_mutton", "Raw Mutton", ItemLook::Meat, { 0x8c2a2a, 0xc85450, 0xf4b4a8 }, BlockTile::RawMeat, 2, 1.2f),
            food("cooked_mutton", "Roast Mutton", ItemLook::Meat, { 0x55301a, 0x8e5a34, 0xc48c5a }, BlockTile::CookedMeat, 6, 9.6f),
            food("raw_chicken", "Raw Chicken", ItemLook::Drumstick, { 0xc08878, 0xecbcaa, 0xffe4d8 }, BlockTile::PigSkin, 2, 1.2f),
            food("cooked_chicken", "Roast Chicken", ItemLook::Drumstick, { 0x7a4418, 0xbe7c38, 0xecb874 }, BlockTile::CookedMeat, 6, 7.2f),
            food("raw_venison", "Raw Venison", ItemLook::Meat, { 0x5e1418, 0x962c2e, 0xd8847c }, BlockTile::RawMeat, 3, 1.8f),
            food("cooked_venison", "Venison Steak", ItemLook::Meat, { 0x3c1e10, 0x6c3e22, 0xa46c40 }, BlockTile::CookedMeat, 8, 11.0f),
            food("rotten_flesh", "Rotten Flesh", ItemLook::Meat, { 0x4a4420, 0x7a6c38, 0xa89c60 }, BlockTile::RottenSkin, 2, 0.2f),
            recall,
            heart,
            tool("wooden_pickaxe", "Wooden Pickaxe", ToolKind::Pickaxe, ItemLook::Pickaxe, 0, 2.0f),
            tool("stone_pickaxe", "Stone Pickaxe", ToolKind::Pickaxe, ItemLook::Pickaxe, 1, 2.0f),
            tool("iron_pickaxe", "Iron Pickaxe", ToolKind::Pickaxe, ItemLook::Pickaxe, 2, 2.0f),
            tool("diamond_pickaxe", "Diamond Pickaxe", ToolKind::Pickaxe, ItemLook::Pickaxe, 3, 2.0f),
            tool("wooden_axe", "Wooden Axe", ToolKind::Axe, ItemLook::Axe, 0, 3.0f),
            tool("stone_axe", "Stone Axe", ToolKind::Axe, ItemLook::Axe, 1, 3.0f),
            tool("iron_axe", "Iron Axe", ToolKind::Axe, ItemLook::Axe, 2, 3.0f),
            tool("diamond_axe", "Diamond Axe", ToolKind::Axe, ItemLook::Axe, 3, 3.0f),
            tool("wooden_shovel", "Wooden Shovel", ToolKind::Shovel, ItemLook::Shovel, 0, 1.5f),
            tool("stone_shovel", "Stone Shovel", ToolKind::Shovel, ItemLook::Shovel, 1, 1.5f),
            tool("iron_shovel", "Iron Shovel", ToolKind::Shovel, ItemLook::Shovel, 2, 1.5f),
            tool("diamond_shovel", "Diamond Shovel", ToolKind::Shovel, ItemLook::Shovel, 3, 1.5f),
            tool("wooden_sword", "Wooden Sword", ToolKind::Sword, ItemLook::Sword, 0, 4.0f),
            tool("stone_sword", "Stone Sword", ToolKind::Sword, ItemLook::Sword, 1, 4.0f),
            tool("iron_sword", "Iron Sword", ToolKind::Sword, ItemLook::Sword, 2, 4.0f),
            tool("diamond_sword", "Diamond Sword", ToolKind::Sword, ItemLook::Sword, 3, 4.0f),
            tool("wooden_hoe", "Wooden Hoe", ToolKind::Hoe, ItemLook::Hoe, 0, 1.0f),
            tool("stone_hoe", "Stone Hoe", ToolKind::Hoe, ItemLook::Hoe, 1, 1.0f),
            tool("iron_hoe", "Iron Hoe", ToolKind::Hoe, ItemLook::Hoe, 2, 1.0f),
            tool("diamond_hoe", "Diamond Hoe", ToolKind::Hoe, ItemLook::Hoe, 3, 1.0f),
            armor("leather_cap", "Leather Cap", ArmorSlot::Head, kTan, leather, 1, 70),
            armor("leather_tunic", "Leather Tunic", ArmorSlot::Chest, kTan, leather, 3, 100),
            armor("leather_pants", "Leather Pants", ArmorSlot::Legs, kTan, leather, 2, 92),
            armor("leather_boots", "Leather Boots", ArmorSlot::Feet, kTan, leather, 1, 80),
            armor("iron_helmet", "Iron Helmet", ArmorSlot::Head, kIron, iron, 2, 200),
            armor("iron_chestplate", "Iron Chestplate", ArmorSlot::Chest, kIron, iron, 6, 290),
            armor("iron_leggings", "Iron Leggings", ArmorSlot::Legs, kIron, iron, 5, 270),
            armor("iron_boots", "Iron Boots", ArmorSlot::Feet, kIron, iron, 2, 235),
            armor("diamond_helmet", "Diamond Helmet", ArmorSlot::Head, kGem, gem, 3, 440),
            armor("diamond_chestplate", "Diamond Chestplate", ArmorSlot::Chest, kGem, gem, 8, 640),
            armor("diamond_leggings", "Diamond Leggings", ArmorSlot::Legs, kGem, gem, 6, 600),
            armor("diamond_boots", "Diamond Boots", ArmorSlot::Feet, kGem, gem, 3, 520),
            tool("stone_dagger", "Stone Dagger", ToolKind::Dagger, ItemLook::Dagger, 1, 2.0f),
            tool("iron_dagger", "Iron Dagger", ToolKind::Dagger, ItemLook::Dagger, 2, 2.0f),
            tool("diamond_dagger", "Diamond Dagger", ToolKind::Dagger, ItemLook::Dagger, 3, 2.0f),
            tool("stone_greatsword", "Stone Greatsword", ToolKind::Greatsword, ItemLook::Greatsword, 1, 7.0f),
            tool("iron_greatsword", "Iron Greatsword", ToolKind::Greatsword, ItemLook::Greatsword, 2, 7.0f),
            tool("diamond_greatsword", "Diamond Greatsword", ToolKind::Greatsword, ItemLook::Greatsword, 3, 7.0f),
            shield("wooden_shield", "Wooden Shield", kOak, BlockTile::SprucePlanks, 0, 180),
            shield("iron_shield", "Iron Shield", kIron, iron, 2, 420),
            staff,
        };
    }();
    return items;
}
}

const ItemDefinition& itemDefinition(ItemId id)
{
    static const ItemDefinition plain{};
    if (id < kFirstItem || id > Items::LastItem)
        return plain;
    return table()[id - kFirstItem];
}

std::uint8_t maxStackOf(ItemId id)
{
    if (isBlockItem(id))
        return Engine::Voxel::isBed(id) ? 1 : 64;
    return itemDefinition(id).maxStack;
}

constexpr std::array<std::pair<std::string_view, std::string_view>, 6> kShownNames{ { { "wood", "Oak Log" },
                                                                                      { "birch_wood", "Birch Log" },
                                                                                      { "pine_wood", "Spruce Log" },
                                                                                      { "leaves", "Oak Leaves" },
                                                                                      { "pine_leaves", "Spruce Leaves" },
                                                                                      { "brick", "Bricks" } } };

std::string titleCase(std::string_view key)
{
    std::string text;
    bool start = true;
    for (const char c : key) {
        if (c == '_') {
            text.push_back(' ');
            start = true;
            continue;
        }
        text.push_back(start ? static_cast<char>(std::toupper(static_cast<unsigned char>(c))) : c);
        start = false;
    }
    return text;
}

std::string itemName(ItemId id)
{
    if (isBlockItem(id)) {
        const std::string_view key = Engine::Voxel::blockDefinition(id).name;
        for (const auto& [plain, shown] : kShownNames)
            if (plain == key)
                return std::string(shown);
        return titleCase(key);
    }
    return std::string(itemDefinition(id).name);
}

std::string_view itemKey(ItemId id)
{
    return isBlockItem(id) ? Engine::Voxel::blockDefinition(id).name : itemDefinition(id).key;
}

std::optional<ItemId> findItem(std::string_view key)
{
    for (ItemId id = kFirstItem; id <= Items::LastItem; ++id)
        if (itemDefinition(id).key == key)
            return id;
    for (const Engine::Voxel::BlockId id : Engine::Voxel::kCreativeBlocks)
        if (Engine::Voxel::blockDefinition(id).name == key)
            return id;
    const auto called = [key](ItemId id) {
        const std::string name = itemName(id);
        return std::ranges::equal(name, key, [](char a, char b) {
            return (a == ' ' ? '_' : static_cast<char>(std::tolower(static_cast<unsigned char>(a)))) == b;
        });
    };
    for (ItemId id = kFirstItem; id <= Items::LastItem; ++id)
        if (called(id))
            return id;
    for (const Engine::Voxel::BlockId id : Engine::Voxel::kCreativeBlocks)
        if (called(id))
            return id;
    return std::nullopt;
}

float fuelSecondsOf(ItemId id)
{
    using namespace Engine::Voxel;
    if (!isBlockItem(id))
        return itemDefinition(id).fuelSeconds;
    static const ItemId coalBlock = *findItem("coal_block");
    if (id == coalBlock)
        return 800.0f;
    const BlockDefinition& block = blockDefinition(id);
    if (block.category == BlockCategory::Wood || id == Blocks::CraftingTable || id == Blocks::Chest)
        return 15.0f;
    const std::string_view name = block.name;
    if (block.category == BlockCategory::Shaped &&
        (block.shape == BlockShape::Fence || block.shape == BlockShape::Gate || block.shape == BlockShape::Trapdoor ||
         block.shape == BlockShape::Door || block.shape == BlockShape::Sign || block.shape == BlockShape::Beam ||
         name.starts_with("oak_") || name.starts_with("birch_") || name.starts_with("spruce_") || name.starts_with("dark_oak_")))
        return 7.5f;
    return 0.0f;
}

bool sameKind(const ItemStack& a, const ItemStack& b) noexcept
{
    return a.id == b.id && a.wear == b.wear && a.quality == b.quality;
}

bool hasQuality(ItemId id)
{
    return itemDefinition(id).durability > 0;
}

std::string_view qualityName(Quality quality) noexcept
{
    constexpr std::array<std::string_view, kQualities> names{ "Common", "Fine", "Superior", "Masterwork" };
    return names[static_cast<std::size_t>(quality)];
}

std::uint32_t qualityColor(Quality quality) noexcept
{
    constexpr std::array<std::uint32_t, kQualities> colors{ 0xa4b0bc, 0x7fd06a, 0x5aa9ff, 0xffb23e };
    return colors[static_cast<std::size_t>(quality)];
}

std::string stackName(const ItemStack& stack)
{
    const std::string name = itemName(stack.id);
    return stack.quality == Quality::Common ? name : std::string(qualityName(stack.quality)) + " " + name;
}

int durabilityOf(const ItemStack& stack)
{
    constexpr std::array<int, kQualities> hundredths{ 100, 125, 160, 220 };
    return itemDefinition(stack.id).durability * hundredths[static_cast<std::size_t>(stack.quality)] / 100;
}

float damageOf(const ItemStack& stack)
{
    constexpr std::array<float, kQualities> scale{ 1.0f, 1.10f, 1.20f, 1.35f };
    return itemDefinition(stack.id).damage * scale[static_cast<std::size_t>(stack.quality)];
}

int protectionOf(const ItemStack& stack)
{
    const int plain = itemDefinition(stack.id).protection;
    return plain == 0 ? 0 : plain + static_cast<int>(stack.quality) / 2 + (stack.quality == Quality::Masterwork ? 1 : 0);
}
}
