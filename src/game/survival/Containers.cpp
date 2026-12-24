#include "Containers.hpp"

#include "game/Dice.hpp"
#include "game/items/Recipes.hpp"
#include "game/world/Record.hpp"
#include "game/world/SavedGame.hpp"

#include <algorithm>
#include <cmath>

namespace Game {
namespace {
namespace Blocks = Engine::Voxel::Blocks;
using Engine::Voxel::Int3;

struct Find {
    ItemId item;
    int low;
    int high;
    float chance;
};

std::string cellText(Int3 cell)
{
    return std::to_string(cell.x) + " " + std::to_string(cell.y) + " " + std::to_string(cell.z);
}

bool furnaceCanCook(const Furnace& furnace, const Smelting& result)
{
    if (furnace.output.empty())
        return true;
    return furnace.output.id == result.result && furnace.output.count < maxStackOf(result.result);
}

void useOne(ItemStack& stack)
{
    if (--stack.count == 0)
        stack = {};
}
}

Chest& Containers::chestAt(Cell cell, const std::function<Chest()>& found)
{
    if (const auto known = chests.find(cell); known != chests.end())
        return known->second;
    return chests.emplace(cell, found()).first->second;
}

std::vector<ItemStack> Containers::empty(Cell cell)
{
    std::vector<ItemStack> contents;
    const auto take = [&contents](std::span<const ItemStack> stacks) {
        for (const ItemStack& stack : stacks)
            if (!stack.empty())
                contents.push_back(stack);
    };
    if (const auto chest = chests.find(cell); chest != chests.end()) {
        take(chest->second.slots);
        chests.erase(chest);
    }
    if (const auto furnace = furnaces.find(cell); furnace != furnaces.end()) {
        take(std::array{ furnace->second.input, furnace->second.fuel, furnace->second.output });
        furnaces.erase(furnace);
    }
    growing.erase(cell);
    return contents;
}

bool stepFurnace(Furnace& furnace, float seconds)
{
    const bool wasLit = furnace.lit();
    const std::optional<Smelting> result = furnace.input.empty() ? std::nullopt : smeltingOf(furnace.input.id);
    const bool ready = result && furnaceCanCook(furnace, *result);
    furnace.burning = std::max(0.0f, furnace.burning - seconds);
    if (furnace.burning <= 0.0f && ready && !furnace.fuel.empty()) {
        const float fuel = fuelSecondsOf(furnace.fuel.id);
        if (fuel > 0.0f) {
            furnace.burning = furnace.burnTotal = fuel;
            useOne(furnace.fuel);
        }
    }
    if (ready && furnace.lit()) {
        furnace.cooked += seconds;
        if (furnace.cooked >= kSmeltSeconds) {
            furnace.cooked = 0.0f;
            if (furnace.output.empty())
                furnace.output = { result->result, 0, 0 };
            ++furnace.output.count;
            furnace.experience += result->experience;
            useOne(furnace.input);
        }
    } else {
        furnace.cooked = std::max(0.0f, furnace.cooked - 2.0f * seconds);
    }
    return furnace.lit() != wasLit;
}

Containers::Changes Containers::tick(float seconds, const std::function<bool(Cell)>& loaded)
{
    Changes changes;
    for (auto& [cell, furnace] : furnaces)
        if (loaded(cell) && stepFurnace(furnace, seconds))
            changes.furnaces.emplace_back(cell, furnace.lit());
    for (auto& [cell, left] : growing) {
        if (!loaded(cell))
            continue;
        left -= seconds;
        if (left <= 0.0f)
            changes.ripened.push_back(cell);
    }
    for (const Cell cell : changes.ripened)
        growing.erase(cell);
    return changes;
}

std::string Containers::save() const
{
    std::string text;
    for (const auto& [cell, chest] : chests)
        text += "chest " + cellText(cell) + " " + encodeStacks(chest.slots) + "\n";
    for (const auto& [cell, furnace] : furnaces) {
        if (furnace.idle())
            continue;
        const std::array<ItemStack, 3> stacks{ furnace.input, furnace.fuel, furnace.output };
        text += "furnace " + cellText(cell) + " " + encodeStacks(stacks) + " " + std::to_string(furnace.burning) + " " +
                std::to_string(furnace.burnTotal) + " " + std::to_string(furnace.cooked) + " " + std::to_string(furnace.experience) + "\n";
    }
    for (const auto& [cell, left] : growing)
        text += "plant " + cellText(cell) + " " + std::to_string(left) + "\n";
    return text;
}

void Containers::load(const std::string& text)
{
    for (const std::string_view row : splitText(text, '\n')) {
        const std::vector<std::string_view> parts = splitText(row, ' ');
        if (parts.size() < 5)
            continue;
        const Cell cell{ Record::number(parts[1], 0), Record::number(parts[2], 0), Record::number(parts[3], 0) };
        const auto seconds = [&](std::size_t index) {
            const float value = parts.size() > index ? Record::number(parts[index], 0.0f) : 0.0f;
            return std::isfinite(value) ? std::clamp(value, 0.0f, 10000.0f) : 0.0f;
        };
        if (parts[0] == "chest") {
            decodeStacks(parts[4], chests[cell].slots);
        } else if (parts[0] == "furnace") {
            std::array<ItemStack, 3> stacks{};
            decodeStacks(parts[4], stacks);
            furnaces[cell] = { stacks[0], stacks[1], stacks[2], seconds(5), seconds(6), seconds(7), seconds(8) };
        } else if (parts[0] == "plant") {
            growing[cell] = seconds(4);
        }
    }
}

Chest treasure(Treasure kind, std::uint64_t seed)
{
    using namespace Items;
    static const std::vector<Find> village{
        { Bread, 1, 4, 0.7f },        { Apple, 1, 4, 0.6f },           { Seeds, 2, 6, 0.55f },
        { WheatGrain, 2, 7, 0.5f },   { Blocks::Torch, 3, 8, 0.6f },   { Stick, 2, 6, 0.4f },
        { Coal, 2, 6, 0.5f },         { IronIngot, 1, 3, 0.35f },      { Leather, 1, 3, 0.35f },
        { StonePickaxe, 1, 1, 0.2f }, { Blocks::Sapling, 1, 3, 0.4f }, { Bone, 1, 3, 0.25f },
        { Arrow, 2, 7, 0.3f },        { LeatherBoots, 1, 1, 0.12f },
    };
    static const std::vector<Find> crypt{
        { GoldIngot, 1, 4, 0.55f },   { IronIngot, 2, 6, 0.7f },     { AetherShard, 1, 3, 0.6f }, { Diamond, 1, 2, 0.35f },
        { Bread, 1, 4, 0.5f },        { Bone, 2, 6, 0.6f },          { Arrow, 5, 14, 0.6f },      { Bow, 1, 1, 0.3f },
        { GoldenApple, 1, 1, 0.45f }, { RecallCrystal, 1, 1, 0.4f }, { IronSword, 1, 1, 0.3f },   { IronHelmet, 1, 1, 0.2f },
        { Coal, 3, 9, 0.5f },         { Lapis, 2, 6, 0.4f },
    };
    Dice dice(seed);
    Chest chest;
    for (const Find& find : kind == Treasure::Village ? village : crypt) {
        if (!dice.chance(find.chance))
            continue;
        const std::size_t slot = dice.next() % kChestSlots;
        ItemStack stack{ find.item, static_cast<std::uint8_t>(dice.between(find.low, find.high)), 0 };
        if (chest.slots[slot].empty())
            chest.slots[slot] = stack;
    }
    return chest;
}

std::vector<Engine::Voxel::PlacedBlock> growTree(Int3 base, std::uint32_t roll, Engine::Voxel::BlockView& blocks)
{
    Dice dice(roll);
    const int trunk = dice.between(4, 6);
    const auto free = [&blocks](Int3 cell) {
        const Engine::Voxel::BlockId id = blocks.get(cell.x, cell.y, cell.z);
        return id == Engine::Voxel::Air || Engine::Voxel::isPlant(id) || id == Blocks::Leaves;
    };
    for (int y = 1; y <= trunk + 2; ++y)
        if (!free({ base.x, base.y + y, base.z }))
            return {};
    std::vector<Engine::Voxel::PlacedBlock> tree;
    for (int y = trunk - 2; y <= trunk + 1; ++y) {
        const int reach = y >= trunk ? 1 : 2;
        for (int z = -reach; z <= reach; ++z) {
            for (int x = -reach; x <= reach; ++x) {
                const bool corner = std::abs(x) == reach && std::abs(z) == reach;
                if ((corner && (y == trunk + 1 || dice.chance(0.6f))) || (x == 0 && z == 0 && y < trunk))
                    continue;
                const Int3 cell{ base.x + x, base.y + y, base.z + z };
                if (free(cell))
                    tree.push_back({ cell, Blocks::Leaves });
            }
        }
    }
    for (int y = 0; y < trunk; ++y)
        tree.push_back({ { base.x, base.y + y, base.z }, Blocks::Wood });
    return tree;
}
}
