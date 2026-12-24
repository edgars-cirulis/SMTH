#pragma once

#include "Inventory.hpp"

#include <array>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace Game {
enum class ItemGroup : std::uint8_t { None, Planks, Logs, Cobble, Wool, AnyCoal, RawMeat };

struct Ingredient {
    ItemId item = kNoItem;
    ItemGroup group = ItemGroup::None;

    bool empty() const noexcept { return item == kNoItem && group == ItemGroup::None; }
    bool accepts(ItemId id) const;
    ItemId example() const;
    std::string name() const;
    friend bool operator==(const Ingredient&, const Ingredient&) = default;
};

enum class RecipePage : std::uint8_t { Tools, Survival, Building, Color };
inline constexpr std::size_t kRecipePages = 4;

struct Recipe {
    ItemStack result;
    std::uint8_t width = 1;
    std::uint8_t height = 1;
    bool shapeless = false;
    RecipePage page = RecipePage::Building;
    std::array<Ingredient, 9> cells{};

    bool needsTable() const noexcept { return width > 2 || height > 2; }
};

struct Need {
    Ingredient what;
    int amount = 0;
};

const std::vector<Recipe>& recipes();
std::vector<Need> needsOf(const Recipe& recipe);
const Recipe* matchRecipe(std::span<const ItemStack> grid, std::size_t gridWidth);
bool canCraft(const Recipe& recipe, const Inventory& inventory);
bool craftFromPack(const Recipe& recipe, Inventory& inventory, const ItemStack& made);
void consumeGrid(std::span<ItemStack> grid) noexcept;

struct Smelting {
    ItemId result = kNoItem;
    float experience = 0.0f;
};
std::optional<Smelting> smeltingOf(ItemId id);
inline constexpr float kSmeltSeconds = 8.0f;
}
