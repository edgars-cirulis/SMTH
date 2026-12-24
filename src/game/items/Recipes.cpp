#include "Recipes.hpp"

#include <algorithm>
#include <stdexcept>
#include <unordered_map>

namespace Game {
namespace {
namespace Blocks = Engine::Voxel::Blocks;
namespace Table = Engine::Voxel::detail;
using Engine::Voxel::BlockId;

ItemId block(std::string_view name)
{
    const std::optional<ItemId> id = findItem(name);
    if (!id)
        throw std::logic_error("Unknown item in a recipe: " + std::string(name));
    return *id;
}

Ingredient one(ItemId id)
{
    return { .item = id };
}
Ingredient one(std::string_view name)
{
    return one(block(name));
}
Ingredient any(ItemGroup group)
{
    return { .group = group };
}

struct Key {
    char symbol = ' ';
    Ingredient what;
};

class Book {
   public:
    void shaped(RecipePage page, ItemId result, int count, std::initializer_list<std::string_view> rows, std::initializer_list<Key> keys)
    {
        Recipe recipe;
        recipe.page = page;
        recipe.result = { result, static_cast<std::uint8_t>(count), 0 };
        recipe.height = static_cast<std::uint8_t>(rows.size());
        recipe.width = static_cast<std::uint8_t>(rows.begin()->size());
        std::size_t cell = 0;
        for (const std::string_view row : rows) {
            for (const char symbol : row) {
                for (const Key& key : keys)
                    if (key.symbol == symbol)
                        recipe.cells[cell] = key.what;
                ++cell;
            }
        }
        list.push_back(recipe);
    }

    void loose(RecipePage page, ItemId result, int count, std::initializer_list<Ingredient> parts)
    {
        Recipe recipe;
        recipe.page = page;
        recipe.shapeless = true;
        recipe.result = { result, static_cast<std::uint8_t>(count), 0 };
        std::copy(parts.begin(), parts.end(), recipe.cells.begin());
        const auto size = static_cast<std::uint8_t>(parts.size());
        recipe.width = size <= 4 ? 2 : 3;
        recipe.height = static_cast<std::uint8_t>((size + recipe.width - 1) / recipe.width);
        list.push_back(recipe);
    }

    void packed(ItemId whole, ItemId part)
    {
        shaped(RecipePage::Building, whole, 1, { "xxx", "xxx", "xxx" }, { { 'x', one(part) } });
        loose(RecipePage::Building, part, 9, { one(whole) });
    }

    void square(std::string_view result, std::string_view from)
    {
        shaped(RecipePage::Building, block(result), 4, { "xx", "xx" }, { { 'x', one(from) } });
    }

    std::vector<Recipe> list;
};

struct ToolSet {
    Ingredient head;
    std::array<ItemId, 5> tools;
};

struct ArmorSet {
    ItemId material;
    ItemId first;
};

void addTools(Book& book)
{
    using namespace Items;
    const Ingredient stick = one(Stick);
    const RecipePage page = RecipePage::Tools;
    const std::array<ToolSet, 4> sets{ {
        { any(ItemGroup::Planks), { WoodPickaxe, WoodAxe, WoodShovel, WoodSword, WoodHoe } },
        { any(ItemGroup::Cobble), { StonePickaxe, StoneAxe, StoneShovel, StoneSword, StoneHoe } },
        { one(IronIngot), { IronPickaxe, IronAxe, IronShovel, IronSword, IronHoe } },
        { one(Diamond), { DiamondPickaxe, DiamondAxe, DiamondShovel, DiamondSword, DiamondHoe } },
    } };
    for (const ToolSet& set : sets) {
        const Key head{ 'x', set.head };
        const Key handle{ '/', stick };
        book.shaped(page, set.tools[0], 1, { "xxx", " / ", " / " }, { head, handle });
        book.shaped(page, set.tools[1], 1, { "xx", "x/", " /" }, { head, handle });
        book.shaped(page, set.tools[2], 1, { "x", "/", "/" }, { head, handle });
        book.shaped(page, set.tools[3], 1, { "x", "x", "/" }, { head, handle });
        book.shaped(page, set.tools[4], 1, { "xx", " /", " /" }, { head, handle });
    }
    const std::array<std::pair<Ingredient, int>, 3> blades{ { { any(ItemGroup::Cobble), 0 }, { one(IronIngot), 1 }, { one(Diamond), 2 } } };
    for (const auto& [metal, tier] : blades) {
        const Key head{ 'x', metal };
        const Key handle{ '/', stick };
        book.shaped(page, static_cast<ItemId>(StoneDagger + tier), 1, { "x", "/" }, { head, handle });
        book.shaped(page, static_cast<ItemId>(StoneGreatsword + tier), 1, { " x ", " x ", "x/x" }, { head, handle });
    }
    book.shaped(page, WoodShield, 1, { "xix", "xxx", " x " }, { { 'x', any(ItemGroup::Planks) }, { 'i', one(IronIngot) } });
    book.shaped(page, IronShield, 1, { "xpx", "xxx", " x " }, { { 'x', one(IronIngot) }, { 'p', any(ItemGroup::Planks) } });
    book.shaped(page, AetherStaff, 1, { " a ", "gsg", " s " }, { { 'a', one(AetherShard) }, { 'g', one(GoldIngot) }, { 's', stick } });
    const std::array<ArmorSet, 3> armor{ { { Leather, LeatherCap }, { IronIngot, IronHelmet }, { Diamond, DiamondHelmet } } };
    for (const ArmorSet& set : armor) {
        const Key plate{ 'x', one(set.material) };
        const auto piece = [&](int offset) { return static_cast<ItemId>(set.first + offset); };
        book.shaped(page, piece(0), 1, { "xxx", "x x" }, { plate });
        book.shaped(page, piece(1), 1, { "x x", "xxx", "xxx" }, { plate });
        book.shaped(page, piece(2), 1, { "xxx", "x x", "x x" }, { plate });
        book.shaped(page, piece(3), 1, { "x x", "x x" }, { plate });
    }
    book.shaped(page, Bow, 1, { " /s", "/ s", " /s" }, { { '/', stick }, { 's', one(String) } });
    book.shaped(page, Arrow, 6, { "f", "/", "w" }, { { 'f', one(Flint) }, { '/', stick }, { 'w', one(Feather) } });
}

void addSurvival(Book& book)
{
    using namespace Items;
    const RecipePage page = RecipePage::Survival;
    const Ingredient planks = any(ItemGroup::Planks);
    const Ingredient stick = one(Stick);
    book.shaped(page, Stick, 4, { "x", "x" }, { { 'x', planks } });
    book.shaped(page, Blocks::CraftingTable, 1, { "xx", "xx" }, { { 'x', planks } });
    book.shaped(page, Blocks::Torch, 4, { "c", "/" }, { { 'c', any(ItemGroup::AnyCoal) }, { '/', stick } });
    book.shaped(page, Blocks::Furnace, 1, { "xxx", "x x", "xxx" }, { { 'x', any(ItemGroup::Cobble) } });
    book.shaped(page, Blocks::Chest, 1, { "xxx", "x x", "xxx" }, { { 'x', planks } });
    book.shaped(page, Blocks::Bed, 1, { "www", "xxx" }, { { 'w', any(ItemGroup::Wool) }, { 'x', planks } });
    book.shaped(page, Blocks::Ladder, 3, { "/ /", "///", "/ /" }, { { '/', stick } });
    book.shaped(page, Blocks::Lantern, 1, { "i", "t" }, { { 'i', one(IronIngot) }, { 't', one(Blocks::Torch) } });
    book.shaped(page, Bread, 1, { "xxx" }, { { 'x', one(WheatGrain) } });
    book.shaped(page, GoldenApple, 1, { " g ", "gag", " g " }, { { 'g', one(GoldIngot) }, { 'a', one(Apple) } });
    book.shaped(page, RecallCrystal, 2, { " r ", "gsg", " r " },
                { { 'r', one(RedDust) }, { 'g', one(GoldIngot) }, { 's', one(AetherShard) } });
    book.loose(page, Blocks::WhiteWool, 1, { one(String), one(String), one(String), one(String) });
    book.loose(page, Seeds, 2, { one(WheatGrain) });
}

void addWood(Book& book)
{
    struct Wood {
        std::string_view planks;
        std::array<std::string_view, 2> logs;
    };
    constexpr std::array<Wood, 7> woods{ {
        { "oak_planks", { "wood", "stripped_oak_log" } },
        { "birch_planks", { "birch_wood", "stripped_birch_log" } },
        { "spruce_planks", { "pine_wood", "stripped_spruce_log" } },
        { "cherry_planks", { "cherry_log", "stripped_cherry_log" } },
        { "dark_oak_planks", { "dark_oak_log", "stripped_dark_oak_log" } },
        { "jungle_planks", { "jungle_log", "stripped_jungle_log" } },
        { "acacia_planks", { "acacia_log", "stripped_acacia_log" } },
    } };
    const RecipePage page = RecipePage::Building;
    const Ingredient stick = one(Items::Stick);
    for (const Wood& wood : woods) {
        for (const std::string_view log : wood.logs)
            book.loose(log == wood.logs[0] ? RecipePage::Survival : page, block(wood.planks), 4, { one(log) });
        const auto spec = std::find_if(Table::kWoods.begin(), Table::kWoods.end(),
                                       [&](const Table::WoodSpec& candidate) { return candidate.planks == wood.planks; });
        const Key plank{ 'x', one(wood.planks) };
        const Key rod{ '/', stick };
        book.shaped(page, block(spec->fence), 3, { "x/x", "x/x" }, { plank, rod });
        book.shaped(page, block(spec->gate), 1, { "/x/", "/x/" }, { plank, rod });
        book.shaped(page, block(spec->door), 3, { "xx", "xx", "xx" }, { plank });
        book.shaped(page, block(spec->trapdoor), 2, { "xxx", "xxx" }, { plank });
        book.shaped(page, block(spec->sign), 3, { "xxx", "xxx", " / " }, { plank, rod });
        book.shaped(page, block(spec->beam), 6, { "xxx" }, { { 'x', one(wood.logs[0]) } });
    }
}

void addBuilding(Book& book)
{
    using namespace Items;
    const RecipePage page = RecipePage::Building;
    for (const Table::FamilySpec& family : Table::kFamilies) {
        const Key full{ 'x', one(family.full) };
        book.shaped(page, block(family.slab), 6, { "xxx" }, { full });
        book.shaped(page, block(family.stairs), 4, { "x  ", "xx ", "xxx" }, { full });
    }
    for (const Table::WallSpec& wall : Table::kWalls)
        book.shaped(page, block(wall.name), 6, { "xxx", "xxx" }, { { 'x', one(wall.full) } });

    book.square("stone_bricks", "stone");
    book.square("polished_granite", "granite");
    book.square("polished_diorite", "diorite");
    book.square("polished_andesite", "andesite");
    book.square("polished_deepslate", "cobbled_deepslate");
    book.square("deepslate_bricks", "polished_deepslate");
    book.square("deepslate_tiles", "deepslate_bricks");
    book.square("cut_sandstone", "sandstone");
    book.square("brick", "terracotta");
    book.square("quartz_block", "calcite");
    book.square("quartz_bricks", "quartz_block");
    book.square("cut_copper", "copper_block");
    book.square("packed_ice", "ice");
    book.shaped(page, Blocks::Sandstone, 1, { "xx", "xx" }, { { 'x', one(Blocks::Sand) } });
    book.shaped(page, block("red_sandstone"), 1, { "xx", "xx" }, { { 'x', one(Blocks::RedSand) } });
    book.shaped(page, block("mud_bricks"), 2, { "ms", "sm" }, { { 'm', one(Blocks::Mud) }, { 's', one(WheatGrain) } });
    book.shaped(page, block("chiseled_stone_bricks"), 1, { "x", "x" }, { { 'x', one("stone_brick_slab") } });
    book.loose(page, block("mossy_cobblestone"), 1, { one(Blocks::Cobblestone), one(Blocks::Moss) });
    book.loose(page, block("mossy_stone_bricks"), 1, { one("stone_bricks"), one(Blocks::Moss) });
    book.loose(page, Blocks::CoarseDirt, 2, { one(Blocks::Dirt), one(Blocks::Gravel) });
    book.loose(page, Blocks::Mud, 1, { one(Blocks::Dirt), one(Blocks::Clay) });
    book.loose(page, block("plaster"), 4, { one(Blocks::Sand), one(Blocks::Sand), one(Blocks::Clay), one(Bone) });
    book.loose(page, block("plaster"), 4, { one(Blocks::Calcite), one(Blocks::Sand) });
    book.shaped(page, block("timber_plaster"), 4, { "xpx", "p p", "xpx" }, { { 'x', one(Stick) }, { 'p', one("plaster") } });
    book.shaped(page, block("cross_timber_plaster"), 4, { "xpx", "pxp", "xpx" }, { { 'x', one(Stick) }, { 'p', one("plaster") } });
    book.shaped(page, block("clay_roof_tiles"), 6, { " x ", "xxx" }, { { 'x', one(Blocks::Terracotta) } });
    book.shaped(page, block("brown_roof_tiles"), 6, { " x ", "xxx" }, { { 'x', one("spruce_planks") } });
    book.shaped(page, block("slate_roof_tiles"), 6, { " x ", "xxx" }, { { 'x', one("cobbled_deepslate") } });
    book.shaped(page, Blocks::GlassPane, 16, { "xxx", "xxx" }, { { 'x', one(Blocks::Glass) } });
    book.shaped(page, block("bookshelf"), 1, { "xxx", "lll", "xxx" }, { { 'x', any(ItemGroup::Planks) }, { 'l', one(Leather) } });
    book.shaped(page, Blocks::SeaLantern, 2, { "xgx", "gsg", "xgx" },
                { { 'x', one(Blocks::Glass) }, { 'g', one(Lapis) }, { 's', one(Blocks::Glowstone) } });
    book.shaped(page, Blocks::Glowstone, 1, { "rgr", "gtg", "rgr" },
                { { 'r', one(RedDust) }, { 'g', one(Blocks::Glass) }, { 't', one(Blocks::Torch) } });
    book.packed(block("iron_block"), IronIngot);
    book.packed(block("gold_block"), GoldIngot);
    book.packed(block("copper_block"), CopperIngot);
    book.packed(block("diamond_block"), Diamond);
    book.packed(block("lapis_block"), Lapis);
    book.packed(block("coal_block"), Coal);
    book.packed(block("hay_bale"), WheatGrain);
}

void addColors(Book& book)
{
    using namespace Items;
    const std::array<Ingredient, Engine::Voxel::kColorCount> pigments{
        one(Bone),
        one(Blocks::RedSand),
        one(Blocks::Allium),
        one(Blocks::Cornflower),
        one(Blocks::Dandelion),
        one(Seeds),
        one(Blocks::PinkTulip),
        one(Flint),
        one(Blocks::OxeyeDaisy),
        one(CopperIngot),
        one(Blocks::Heather),
        one(Lapis),
        one(Blocks::BrownMushroom),
        one(Blocks::Fern),
        one(Blocks::Poppy),
        one(Coal),
    };
    const RecipePage page = RecipePage::Color;
    for (std::size_t color = 0; color < Engine::Voxel::kColorCount; ++color) {
        const Ingredient& pigment = pigments[color];
        const ItemId wool = block(Table::kWoolNames[color]);
        book.shaped(page, wool, 4, { " w ", "wpw", " w " }, { { 'w', any(ItemGroup::Wool) }, { 'p', pigment } });
        book.shaped(page, block(Table::kConcreteNames[color]), 8, { "sgs", "gpg", "sgs" },
                    { { 's', one(Blocks::Sand) }, { 'g', one(Blocks::Gravel) }, { 'p', pigment } });
        book.shaped(page, block(Table::kPaintedNames[color]), 4, { " w ", "wpw", " w " },
                    { { 'w', one(Blocks::Terracotta) }, { 'p', pigment } });
        book.shaped(page, block(Table::kCarpetNames[color]), 3, { "ww" }, { { 'w', one(wool) } });
        book.shaped(page, block(Table::kBannerNames[color]), 1, { "w", "w", "/" }, { { 'w', one(wool) }, { '/', one(Stick) } });
    }
}

bool cellsMatch(const Recipe& recipe,
                std::span<const ItemStack> grid,
                std::size_t gridWidth,
                std::size_t left,
                std::size_t top,
                bool mirror)
{
    const std::size_t rows = grid.size() / gridWidth;
    for (std::size_t y = 0; y < rows; ++y) {
        for (std::size_t x = 0; x < gridWidth; ++x) {
            const ItemStack& stack = grid[y * gridWidth + x];
            const bool inside = x >= left && x < left + recipe.width && y >= top && y < top + recipe.height;
            if (!inside) {
                if (!stack.empty())
                    return false;
                continue;
            }
            const std::size_t column = mirror ? recipe.width - 1 - (x - left) : x - left;
            const Ingredient& wanted = recipe.cells[(y - top) * recipe.width + column];
            if (wanted.empty() ? !stack.empty() : (stack.empty() || !wanted.accepts(stack.id)))
                return false;
        }
    }
    return true;
}

bool looseMatch(const Recipe& recipe, std::span<const ItemStack> grid)
{
    std::array<bool, 9> used{};
    std::size_t wanted = 0;
    for (const Ingredient& cell : recipe.cells)
        wanted += cell.empty() ? 0 : 1;
    std::size_t given = 0;
    for (const ItemStack& stack : grid) {
        if (stack.empty())
            continue;
        ++given;
        bool found = false;
        for (std::size_t i = 0; i < wanted && !found; ++i) {
            if (!used[i] && recipe.cells[i].accepts(stack.id)) {
                used[i] = true;
                found = true;
            }
        }
        if (!found)
            return false;
    }
    return given == wanted;
}
}

bool Ingredient::accepts(ItemId id) const
{
    if (item != kNoItem)
        return id == item;
    switch (group) {
        case ItemGroup::Planks:
            return isBlockItem(id) && std::any_of(Table::kWoods.begin(), Table::kWoods.end(), [id](const Table::WoodSpec& wood) {
                       return Engine::Voxel::blockDefinition(id).name == wood.planks;
                   });
        case ItemGroup::Logs: {
            if (!isBlockItem(id))
                return false;
            const std::string_view name = Engine::Voxel::blockDefinition(id).name;
            return name.ends_with("_log") || name == "wood" || name == "birch_wood" || name == "pine_wood";
        }
        case ItemGroup::Cobble:
            return isBlockItem(id) && (id == Blocks::Cobblestone || Engine::Voxel::blockDefinition(id).name == "cobbled_deepslate");
        case ItemGroup::Wool:
            return id >= Blocks::WhiteWool && id < Blocks::WhiteWool + Engine::Voxel::kColorCount;
        case ItemGroup::AnyCoal:
            return id == Items::Coal || id == Items::Charcoal;
        case ItemGroup::RawMeat:
            return id == Items::RawBeef || id == Items::RawPork || id == Items::RawMutton || id == Items::RawChicken ||
                   id == Items::RawVenison;
        case ItemGroup::None:
            break;
    }
    return false;
}

ItemId Ingredient::example() const
{
    switch (group) {
        case ItemGroup::Planks:
            return Blocks::OakPlanks;
        case ItemGroup::Logs:
            return Blocks::Wood;
        case ItemGroup::Cobble:
            return Blocks::Cobblestone;
        case ItemGroup::Wool:
            return Blocks::WhiteWool;
        case ItemGroup::AnyCoal:
            return Items::Coal;
        case ItemGroup::RawMeat:
            return Items::RawBeef;
        case ItemGroup::None:
            break;
    }
    return item;
}

std::string Ingredient::name() const
{
    switch (group) {
        case ItemGroup::Planks:
            return "Any Planks";
        case ItemGroup::Logs:
            return "Any Log";
        case ItemGroup::Cobble:
            return "Cobblestone";
        case ItemGroup::Wool:
            return "Any Wool";
        case ItemGroup::AnyCoal:
            return "Coal or Charcoal";
        case ItemGroup::RawMeat:
            return "Raw Meat";
        case ItemGroup::None:
            break;
    }
    return itemName(item);
}

const std::vector<Recipe>& recipes()
{
    static const std::vector<Recipe> all = [] {
        Book book;
        addSurvival(book);
        addTools(book);
        addWood(book);
        addBuilding(book);
        addColors(book);
        return std::move(book.list);
    }();
    return all;
}

std::vector<Need> needsOf(const Recipe& recipe)
{
    std::vector<Need> needs;
    for (const Ingredient& cell : recipe.cells) {
        if (cell.empty())
            continue;
        const auto found = std::find_if(needs.begin(), needs.end(), [&](const Need& need) { return need.what == cell; });
        if (found == needs.end())
            needs.push_back({ cell, 1 });
        else
            ++found->amount;
    }
    return needs;
}

const Recipe* matchRecipe(std::span<const ItemStack> grid, std::size_t gridWidth)
{
    if (std::all_of(grid.begin(), grid.end(), [](const ItemStack& stack) { return stack.empty(); }))
        return nullptr;
    const std::size_t gridHeight = grid.size() / gridWidth;
    for (const Recipe& recipe : recipes()) {
        if (recipe.shapeless) {
            if (looseMatch(recipe, grid))
                return &recipe;
            continue;
        }
        if (recipe.width > gridWidth || recipe.height > gridHeight)
            continue;
        for (std::size_t top = 0; top + recipe.height <= gridHeight; ++top)
            for (std::size_t left = 0; left + recipe.width <= gridWidth; ++left)
                if (cellsMatch(recipe, grid, gridWidth, left, top, false) || cellsMatch(recipe, grid, gridWidth, left, top, true))
                    return &recipe;
    }
    return nullptr;
}

bool canCraft(const Recipe& recipe, const Inventory& inventory)
{
    Inventory trial = inventory;
    for (const Need& need : needsOf(recipe))
        if (!trial.take([&](ItemId id) { return need.what.accepts(id); }, need.amount))
            return false;
    return true;
}

bool craftFromPack(const Recipe& recipe, Inventory& inventory, const ItemStack& made)
{
    Inventory trial = inventory;
    for (const Need& need : needsOf(recipe))
        if (!trial.take([&](ItemId id) { return need.what.accepts(id); }, need.amount))
            return false;
    if (!trial.hasRoomFor(made))
        return false;
    trial.add(made);
    inventory = trial;
    return true;
}

void consumeGrid(std::span<ItemStack> grid) noexcept
{
    for (ItemStack& stack : grid) {
        if (stack.empty())
            continue;
        if (--stack.count == 0)
            stack = {};
    }
}

std::optional<Smelting> smeltingOf(ItemId id)
{
    static const std::unordered_map<ItemId, Smelting> table = [] {
        using namespace Items;
        std::unordered_map<ItemId, Smelting> map{
            { RawIron, { IronIngot, 0.7f } },
            { RawGold, { GoldIngot, 1.0f } },
            { RawCopper, { CopperIngot, 0.7f } },
            { RawBeef, { CookedBeef, 0.35f } },
            { RawPork, { CookedPork, 0.35f } },
            { RawMutton, { CookedMutton, 0.35f } },
            { RawChicken, { CookedChicken, 0.35f } },
            { RawVenison, { CookedVenison, 0.35f } },
            { Blocks::IronOre, { IronIngot, 0.7f } },
            { Blocks::GoldOre, { GoldIngot, 1.0f } },
            { Blocks::CopperOre, { CopperIngot, 0.7f } },
            { Blocks::Sand, { Blocks::Glass, 0.1f } },
            { Blocks::RedSand, { Blocks::Glass, 0.1f } },
            { Blocks::Clay, { Blocks::Terracotta, 0.2f } },
            { Blocks::Cobblestone, { Blocks::Stone, 0.1f } },
            { Blocks::Stone, { block("smooth_stone"), 0.1f } },
            { Blocks::Sandstone, { block("smooth_sandstone"), 0.1f } },
            { block("cobbled_deepslate"), { Blocks::Deepslate, 0.1f } },
            { block("stone_bricks"), { block("cracked_stone_bricks"), 0.1f } },
        };
        for (const BlockId log : Engine::Voxel::kCreativeBlocks)
            if (any(ItemGroup::Logs).accepts(log))
                map[log] = { Charcoal, 0.15f };
        return map;
    }();
    const auto found = table.find(id);
    return found == table.end() ? std::nullopt : std::optional(found->second);
}
}
