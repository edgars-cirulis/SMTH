#ifdef NDEBUG
#undef NDEBUG
#endif
#include "game/items/Inventory.hpp"
#include "game/items/Items.hpp"
#include "game/items/Recipes.hpp"
#include "game/survival/Mining.hpp"
#include "game/survival/Vitals.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <set>

using namespace Game;
namespace Blocks = Engine::Voxel::Blocks;

namespace {
void testItems()
{
    std::set<std::string_view> keys;
    for (ItemId id = kFirstItem; id <= Items::LastItem; ++id) {
        const ItemDefinition& item = itemDefinition(id);
        assert(!item.key.empty() && !item.name.empty());
        assert(keys.insert(item.key).second);
        assert(findItem(item.key) == id);
        assert(item.maxStack >= 1 && item.maxStack <= 64);
        assert((item.durability > 0) == (item.tool != ToolKind::None || item.armor != ArmorSlot::None));
        assert((item.hunger > 0) == (item.saturation > 0.0f));
    }
    for (const Engine::Voxel::BlockId id : Engine::Voxel::kCreativeBlocks)
        assert(findItem(itemKey(id)) == id);
    assert(itemDefinition(Items::IronPickaxe).tool == ToolKind::Pickaxe && itemDefinition(Items::IronPickaxe).tier == 2);
    assert(itemDefinition(Items::DiamondBoots).armor == ArmorSlot::Feet);
    assert(!findItem("no_such_thing"));
    assert(itemName(Blocks::OakPlanks) == "Oak Planks");
    assert(fuelSecondsOf(Items::Coal) == 80.0f && fuelSecondsOf(Blocks::OakPlanks) > 0.0f && fuelSecondsOf(Blocks::Stone) == 0.0f);
}

void testInventory()
{
    Inventory pack;
    assert(pack.add({ Blocks::Dirt, 40, 0 }) == 40);
    assert(pack.add({ Blocks::Dirt, 40, 0 }) == 40);
    assert(pack.slots[0].count == 64 && pack.slots[1].count == 16);
    assert(pack.count([](ItemId id) { return id == Blocks::Dirt; }) == 80);
    assert(pack.take([](ItemId id) { return id == Blocks::Dirt; }, 70));
    assert(!pack.take([](ItemId id) { return id == Blocks::Dirt; }, 11));
    assert(pack.count([](ItemId id) { return id == Blocks::Dirt; }) == 10);

    pack.clear();
    for (std::size_t i = 0; i < kPackSize; ++i)
        assert(pack.add({ Items::WoodSword, 1, 0 }) == 1);
    assert(pack.add({ Items::WoodSword, 1, 0 }) == 0);
    assert(!pack.hasRoomFor({ Items::Coal, 1, 0 }));

    ItemStack slot{ Items::Coal, 9, 0 };
    ItemStack held;
    clickSlot(slot, held, true);
    assert(held.count == 5 && slot.count == 4);
    clickSlot(slot, held, true);
    assert(held.count == 4 && slot.count == 5);
    clickSlot(slot, held, false);
    assert(held.empty() && slot.count == 9);

    ItemStack sword{ Items::WoodSword, 1, 0 };
    const int life = itemDefinition(Items::WoodSword).durability;
    for (int i = 0; i < life - 1; ++i)
        assert(!wearItem(sword, 1));
    assert(wearItem(sword, 1) && sword.empty());

    Inventory dressed;
    dressed.armor = {
        ItemStack{ Items::IronHelmet, 1, 0 }, { Items::IronChestplate, 1, 0 }, { Items::IronLeggings, 1, 0 }, { Items::IronBoots, 1, 0 }
    };
    assert(dressed.protection() == 15);
}

void testRecipes()
{
    const std::vector<Recipe>& all = recipes();
    assert(all.size() > 200);
    for (const Recipe& recipe : all) {
        assert(!recipe.result.empty() && isRealItem(recipe.result.id));
        assert(recipe.result.count <= maxStackOf(recipe.result.id));
        const std::size_t side = recipe.needsTable() ? 3 : 2;
        std::array<ItemStack, 9> grid{};
        std::size_t loose = 0;
        for (std::size_t i = 0; i < recipe.cells.size(); ++i) {
            if (recipe.cells[i].empty())
                continue;
            const std::size_t x = recipe.shapeless ? loose % side : i % recipe.width;
            const std::size_t y = recipe.shapeless ? loose / side : i / recipe.width;
            grid[y * side + x] = { recipe.cells[i].example(), 1, 0 };
            ++loose;
        }
        const Recipe* found = matchRecipe(std::span<const ItemStack>(grid.data(), side * side), side);
        assert(found);
        if (found->result.id != recipe.result.id)
            std::cerr << "ambiguous: " << itemKey(recipe.result.id) << " and " << itemKey(found->result.id) << "\n";
        assert(found->result.id == recipe.result.id);

        Inventory pack;
        for (const Need& need : needsOf(recipe)) {
            assert(!canCraft(recipe, pack));
            assert(pack.add({ need.what.example(), static_cast<std::uint8_t>(need.amount), 0 }) == need.amount);
        }
        assert(canCraft(recipe, pack));
        assert(craftFromPack(recipe, pack, recipe.result));
        assert(pack.count([&](ItemId id) { return id == recipe.result.id; }) >= recipe.result.count);
        assert(!craftFromPack(recipe, pack, recipe.result));
    }

    std::array<ItemStack, 9> axe{};
    axe[1] = axe[2] = axe[4] = { Blocks::Cobblestone, 1, 0 };
    axe[4 + 0] = { Items::Stick, 1, 0 };
    axe[5] = { Blocks::Cobblestone, 1, 0 };
    axe[7] = { Items::Stick, 1, 0 };
    const Recipe* mirrored = matchRecipe(axe, 3);
    assert(mirrored && mirrored->result.id == Items::StoneAxe);
    axe[0] = { Items::Stick, 1, 0 };
    assert(!matchRecipe(axe, 3));

    assert(smeltingOf(Items::RawIron)->result == Items::IronIngot);
    assert(smeltingOf(Blocks::Wood)->result == Items::Charcoal);
    assert(!smeltingOf(Items::Stick));
}

void testMining()
{
    const MiningConditions fist{};
    const auto with = [](ItemId tool) { return MiningConditions{ .held = tool }; };
    assert(secondsToBreak(Blocks::Bedrock, fist) < 0.0f);
    assert(secondsToBreak(Blocks::Poppy, fist) == 0.0f);
    assert(secondsToBreak(Blocks::Stone, fist) > 4.0f);
    assert(secondsToBreak(Blocks::Stone, with(Items::WoodPickaxe)) < secondsToBreak(Blocks::Stone, fist));
    assert(secondsToBreak(Blocks::Stone, with(Items::DiamondPickaxe)) < secondsToBreak(Blocks::Stone, with(Items::StonePickaxe)));
    assert(secondsToBreak(Blocks::Wood, with(Items::StoneAxe)) < secondsToBreak(Blocks::Wood, fist));
    assert(secondsToBreak(Blocks::Dirt, with(Items::WoodShovel)) < secondsToBreak(Blocks::Dirt, fist));
    assert(secondsToBreak(Blocks::Dirt, { .underwater = true }) > secondsToBreak(Blocks::Dirt, fist));

    assert(lootOf(Blocks::Stone, kNoItem, 1).items.empty());
    assert(lootOf(Blocks::Stone, Items::WoodPickaxe, 1).items.front().id == Blocks::Cobblestone);
    assert(lootOf(Blocks::IronOre, Items::WoodPickaxe, 1).items.empty());
    assert(lootOf(Blocks::IronOre, Items::StonePickaxe, 1).items.front().id == Items::RawIron);
    assert(lootOf(Blocks::DiamondOre, Items::StonePickaxe, 1).items.empty());
    assert(lootOf(Blocks::DiamondOre, Items::IronPickaxe, 1).items.front().id == Items::Diamond);
    assert(lootOf(Blocks::Grass, kNoItem, 1).items.front().id == Blocks::Dirt);
    assert(lootOf(Blocks::RipeWheat, kNoItem, 3).items.size() == 2);
    for (Engine::Voxel::BlockId id = 1; id <= Blocks::LastBlock; ++id) {
        for (std::uint32_t roll = 0; roll < 12; ++roll)
            for (const ItemStack& stack : lootOf(id, Items::DiamondPickaxe, roll).items)
                assert(isRealItem(stack.id) && stack.count > 0 && stack.count <= maxStackOf(stack.id));
        const float seconds = secondsToBreak(id, fist);
        assert(seconds < 60.0f && std::isfinite(seconds));
    }
    int apples = 0;
    for (std::uint32_t roll = 0; roll < 2000; ++roll)
        for (const ItemStack& stack : lootOf(Blocks::Leaves, kNoItem, roll).items)
            apples += stack.id == Items::Apple ? 1 : 0;
    assert(apples > 40 && apples < 200);
    assert(strippedLog(Blocks::Wood) != Engine::Voxel::Air && strippedLog(Blocks::Stone) == Engine::Voxel::Air);
}

void testVitals()
{
    Vitals vitals;
    assert(!vitals.dead() && vitals.maxHealth() == 20.0f);
    assert(vitals.hurt(5.0f, 0, Harm::Zombie) == 5.0f);
    assert(vitals.hurt(3.0f, 0, Harm::Zombie) == 0.0f);
    assert(vitals.hurt(7.0f, 0, Harm::Zombie) == 2.0f);
    for (int i = 0; i < 20; ++i)
        vitals.tick(0.05f, {});
    assert(std::abs(vitals.hurt(5.0f, 10, Harm::Skeleton) - 3.0f) < 1.0e-4f);
    vitals.tick(10.0f, {});
    assert(std::abs(vitals.hurt(5.0f, 10, Harm::Fall) - 5.0f) < 1.0e-4f);

    Vitals hungry;
    hungry.state.saturation = 0.0f;
    hungry.exert(40.0f);
    hungry.tick(0.05f, {});
    assert(hungry.state.hunger == 10.0f);
    assert(hungry.canEat(itemDefinition(Items::Bread)));
    hungry.eat(itemDefinition(Items::Bread));
    assert(hungry.state.hunger == 15.0f && hungry.state.saturation == 6.0f);

    Vitals starving;
    starving.state.hunger = 0.0f;
    starving.state.saturation = 0.0f;
    float lost = 0.0f;
    for (int i = 0; i < 20 * 200; ++i) {
        const Vitals::Upkeep upkeep = starving.tick(0.05f, { .difficulty = Difficulty::Normal });
        lost += starving.hurt(upkeep.damage, 0, upkeep.cause);
    }
    assert(!starving.dead() && std::abs(starving.state.health - 1.0f) < 0.01f && lost > 18.0f);

    Vitals diver;
    int ticks = 0;
    while (!diver.dead() && ticks < 20 * 60) {
        const Vitals::Upkeep upkeep = diver.tick(0.05f, { .breathing = false });
        diver.hurt(upkeep.damage, 0, upkeep.cause);
        ++ticks;
    }
    assert(diver.dead() && ticks > 20 * 20 && ticks < 20 * 40);

    assert(fallDamage(3.0f) == 0.0f && fallDamage(4.0f) == 1.0f && fallDamage(23.0f) == 20.0f);
    assert(levelOf(0).level == 0 && levelOf(8).level == 1 && levelOf(8 + 13).level == 2);
    Vitals veteran;
    veteran.gainExperience(8 + 13 + 18 + 23 + 28);
    assert(levelOf(veteran.state.experience).level == 5 && veteran.maxHealth() == 22.0f);
    veteran.respawn(false);
    assert(veteran.state.experience < 90 && veteran.state.health == veteran.maxHealth());
}
}

int main()
{
    assert(findItem("oak_log") == Blocks::Wood && findItem("steak") == Items::CookedBeef && !findItem("nothing_like_this"));
    testItems();
    testInventory();
    testRecipes();
    testMining();
    testVitals();
    std::cout << "items smoke passed\n";
    return 0;
}
