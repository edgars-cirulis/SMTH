#ifdef NDEBUG
#undef NDEBUG
#endif
#include "engine/voxel/BlockShapes.hpp"
#include "engine/voxel/ChunkManager.hpp"
#include "game/Session.hpp"
#include "game/chat/Commands.hpp"
#include "game/items/Recipes.hpp"
#include "game/world/WorldLibrary.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <filesystem>
#include <iostream>

using namespace Game;
using namespace Engine::Voxel;
namespace fs = std::filesystem;

namespace {
constexpr float kFrame = 1.0f / 30.0f;

const fs::path& root()
{
    static const fs::path folder = fs::temp_directory_path() / "arkvion_session_smoke";
    return folder;
}

struct Trial {
    ChunkManager world{ 1 };
    fs::path folder;
    std::unique_ptr<Session> session;

    explicit Trial(WorldRules rules) : folder(WorldLibrary(root()).create(std::move(rules))) { open(); }

    void open() { session = std::make_unique<Session>(world, folder, Engine::GraphicsSettings{}); }
    Session& operator*() { return *session; }
    Session* operator->() { return session.get(); }

    void run(float seconds, const Controls& controls = {})
    {
        for (float t = 0.0f; t < seconds; t += kFrame) {
            Controls now = controls;
            if (t > 0.0f)
                now.primaryClicked = now.secondaryClicked = now.dropOne = now.dropAll = now.dodge = false;
            session->update(kFrame, now, nullptr);
        }
    }

    void aimAt(const glm::dvec3& point)
    {
        const glm::dvec3 eyes = session->player.pose().position;
        const glm::dvec3 way = glm::normalize(point - eyes);
        session->player.spawn(eyes, static_cast<float>(std::atan2(way.z, way.x)), static_cast<float>(std::asin(way.y)));
    }

    int count(ItemId wanted)
    {
        return session->inventory.count([wanted](ItemId id) { return id == wanted; });
    }

    std::string lastLine() { return session->chat.lines().empty() ? "" : session->chat.lines().back().text; }
};

glm::dvec3 middle(Int3 cell)
{
    return { cell.x + 0.5, cell.y + 0.5, cell.z + 0.5 };
}

Int3 feetCell(Session& session)
{
    const glm::dvec3 feet = session.player.feetPosition();
    return { static_cast<int>(std::floor(feet.x)), static_cast<int>(std::floor(feet.y + 0.01)), static_cast<int>(std::floor(feet.z)) };
}

WorldRules quiet()
{
    return { .name = "Test", .seedText = "4242", .commands = true, .monsters = false, .animals = false };
}

void testMiningAndCrafting()
{
    Trial game(quiet());
    game.run(1.0f);
    assert(!game->creative() && !game->dead() && game->inventory.hand().empty());
    const Int3 feet = feetCell(*game);
    const Int3 log{ feet.x + 2, feet.y + 1, feet.z };
    game.world.setBlock(log.x, log.y, log.z, Blocks::Wood);
    game.world.setBlock(feet.x + 2, feet.y, feet.z, Blocks::Stone);
    game.aimAt(middle(log));
    game.run(1.0f, { .primaryHeld = true });
    assert(game.world.getBlock(log.x, log.y, log.z) == Blocks::Wood && game->breakingShare() > 0.2f);
    game.run(2.6f, { .primaryHeld = true });
    assert(game.world.getBlock(log.x, log.y, log.z) == Air);
    game.run(1.5f, { .move = { .forward = true } });
    game.run(1.0f);
    assert(game.count(Blocks::Wood) == 1);
    assert(game->journal.doneCount() == 1);

    Inventory& pack = game->inventory;
    const auto craft = [&](ItemId wanted) {
        for (const Recipe& recipe : recipes()) {
            if (recipe.result.id == wanted && craftFromPack(recipe, pack, recipe.result)) {
                game->craft(recipe, recipe.result);
                return true;
            }
        }
        return false;
    };
    assert(craft(Blocks::OakPlanks) && !craft(Items::WoodPickaxe));
    pack.add({ Blocks::OakPlanks, 20, 0 });
    assert(craft(Items::Stick) && craft(Blocks::CraftingTable) && craft(Items::WoodPickaxe));
    assert(game->journal.doneCount() == 3);

    pack.clear();
    pack.slots[0] = { Items::WoodPickaxe, 1, 0 };
    pack.selected = 0;
    const Int3 here = feetCell(*game);
    const Int3 rock{ here.x, here.y + 1, here.z + 2 };
    game.world.setBlock(rock.x, rock.y, rock.z, Blocks::Stone);
    game.world.setBlock(rock.x, rock.y - 1, rock.z, Blocks::Stone);
    game.aimAt(middle(rock));
    game.run(1.6f, { .primaryHeld = true });
    assert(game.world.getBlock(rock.x, rock.y, rock.z) == Air && pack.hand().wear == 1);
}

void testPlacingAndStations()
{
    Trial game(quiet());
    game.run(0.5f);
    const Int3 feet = feetCell(*game);
    const Int3 ground{ feet.x + 2, feet.y - 1, feet.z };
    game->inventory.slots[0] = { Blocks::CraftingTable, 2, 0 };
    game.aimAt(middle(ground) + glm::dvec3(0.0, 0.5, 0.0));
    game.run(0.1f, { .secondaryClicked = true });
    const Int3 table{ ground.x, ground.y + 1, ground.z };
    assert(game.world.getBlock(table.x, table.y, table.z) == Blocks::CraftingTable && game->inventory.hand().count == 1);
    game->inventory.clear();
    game.aimAt(middle(table));
    game.run(0.5f);
    game.run(0.1f, { .secondaryClicked = true });
    OpenStation open = game->takeStation();
    assert(open.kind == Station::Table && game->stationInReach(open));

    const Int3 furnace{ feet.x, feet.y, feet.z + 2 };
    game.world.setBlock(furnace.x, furnace.y, furnace.z, Blocks::Furnace);
    Furnace& fire = game->furnaceAt(furnace);
    fire.input = { Items::RawIron, 2, 0 };
    fire.fuel = { Items::Coal, 1, 0 };
    game.run(1.0f);
    assert(isFurnace(game.world.getBlock(furnace.x, furnace.y, furnace.z)) &&
           game.world.getBlock(furnace.x, furnace.y, furnace.z) != Blocks::Furnace);
    game.run(16.0f);
    assert(fire.output.id == Items::IronIngot && fire.output.count == 2 && fire.input.empty() && fire.fuel.empty());

    const Int3 chest{ feet.x - 2, feet.y, feet.z };
    game.world.setBlock(chest.x, chest.y, chest.z, Blocks::Chest);
    Chest& found = game->chestAt(chest);
    const auto stored = std::count_if(found.slots.begin(), found.slots.end(), [](const ItemStack& stack) { return !stack.empty(); });
    assert(stored > 0);
    game->inventory.slots[0] = { Items::DiamondAxe, 1, 0 };
    game.aimAt(middle(chest));
    game.run(1.0f, { .primaryHeld = true });
    assert(game.world.getBlock(chest.x, chest.y, chest.z) == Air && game->drops.count() > 1);
}

void testFarm()
{
    Trial game(quiet());
    game.run(0.5f);
    const Int3 feet = feetCell(*game);
    const Int3 soil{ feet.x + 1, feet.y - 1, feet.z + 1 };
    game.world.setBlock(soil.x, soil.y, soil.z, Blocks::Dirt);
    game.world.setBlock(soil.x, soil.y + 1, soil.z, Air);
    game->inventory.slots[0] = { Items::WoodHoe, 1, 0 };
    game->inventory.slots[1] = { Items::Seeds, 3, 0 };
    game.aimAt(middle(soil) + glm::dvec3(0.0, 0.5, 0.0));
    game.run(0.1f, { .secondaryClicked = true });
    assert(isFarmland(game.world.getBlock(soil.x, soil.y, soil.z)));
    game->inventory.selected = 1;
    game.run(0.5f);
    game.run(0.1f, { .secondaryClicked = true });
    assert(game.world.getBlock(soil.x, soil.y + 1, soil.z) == Blocks::Wheat && game->inventory.hand().count == 2);
    game.run(700.0f);
    assert(game.world.getBlock(soil.x, soil.y + 1, soil.z) == Blocks::RipeWheat);
    game->inventory.selected = 5;
    game->vitals.state.hunger = 20.0f;
    game.run(0.1f, { .secondaryClicked = true });
    assert(game.world.getBlock(soil.x, soil.y + 1, soil.z) == Blocks::Wheat);
    game.run(2.0f);
    assert(game.count(Items::WheatGrain) >= 1);
}

void testDangers()
{
    Trial game(quiet());
    game.run(0.5f);
    const glm::dvec3 feet = game->player.feetPosition();
    game->teleport(feet + glm::dvec3(0.0, 12.0, 0.0));
    game.run(3.0f);
    assert(game->vitals.state.health < 15.0f && game->vitals.state.health > 8.0f);
    game->vitals.state.hunger = 10.0f;
    game->inventory.slots[0] = { Items::Bread, 2, 0 };
    game.run(0.3f);
    game.run(1.6f, { .secondaryClicked = true, .secondaryHeld = true });
    assert(game->vitals.state.hunger >= 14.9f && game.count(Items::Bread) == 1);

    game->inventory.slots[4] = { Items::Diamond, 5, 0 };
    game->hurtPlayer(500.0f, Harm::Zombie);
    assert(game->dead() && game.count(Items::Diamond) == 0 && game->drops.count() >= 2 && !game->deathReason.empty());
    game.run(1.0f, { .move = { .forward = true }, .primaryHeld = true });
    game->respawn();
    assert(!game->dead() && game->vitals.state.health == game->vitals.maxHealth());
    game.run(4.0f);
    assert(glm::distance(game->player.feetPosition(), game->spawnPoint()) < 3.0);

    Trial hard({ .name = "Hard", .seedText = "9", .hardcore = true });
    hard.run(0.3f);
    hard->hurtPlayer(500.0f, Harm::Fall);
    assert(hard->dead() && hard->worldLost());
    hard->respawn();
    assert(hard->creative());
}

void testCombat()
{
    Trial game(quiet());
    game->rules.monsters = true;
    game->timeOfDayHours = 22.0f;
    game.run(0.5f);
    const glm::dvec3 feet = game->player.feetPosition();
    Mob* zombie = game->creatures.spawn(MobKind::Zombie, feet + glm::dvec3(2.2, 0.0, 0.0));
    const std::uint32_t id = zombie->id;
    game->inventory.slots[0] = { Items::IronSword, 1, 0 };
    int swings = 0;
    while (Mob* foe = game->creatures.find(id)) {
        game.aimAt(foe->body.position + glm::dvec3(0.0, 1.0, 0.0));
        game.run(0.5f, { .primaryClicked = true });
        assert(++swings < 40);
    }
    game.run(0.3f);
    assert(swings >= 3 && game->inventory.hand().wear >= 3 && game->statistics.monstersSlain == 1);
    game->creatures.spawn(MobKind::Zombie, feet + glm::dvec3(3.0, 0.0, 0.0));
    game.run(6.0f);
    assert(game->vitals.state.health < 20.0f && !game->dead());
    game->creatures.clear();

    game->inventory.slots[1] = { Items::Bow, 1, 0 };
    game->inventory.slots[2] = { Items::Arrow, 9, 0 };
    game->inventory.selected = 1;
    Mob* cow = game->creatures.spawn(MobKind::Cow, feet + glm::dvec3(0.0, 0.0, 6.0));
    const std::uint32_t target = cow->id;
    game.run(0.5f);
    game.aimAt(game->creatures.find(target)->body.position + glm::dvec3(0.0, 1.0, 0.0));
    game.run(1.2f, { .secondaryClicked = true, .secondaryHeld = true });
    if (Mob* still = game->creatures.find(target))
        game.aimAt(still->body.position + glm::dvec3(0.0, 1.0, 0.0));
    game.run(1.0f);
    assert(game.count(Items::Arrow) == 8);
    const Mob* hit = game->creatures.find(target);
    assert(!hit || hit->health < traitsOf(MobKind::Cow).health);
}

void testCommands()
{
    Trial game(quiet());
    game.run(0.2f);
    const auto say = [&](std::string_view text) { game->enterChat(text); };
    say("/give diamond 5");
    assert(game.count(Items::Diamond) == 5);
    say("/give nothing_real");
    assert(game.lastLine().starts_with("There is no item"));
    say("/time night");
    assert(game->night());
    say("/gamemode creative");
    assert(game->creative());
    say("/gamemode survival");
    say("/summon cow 3");
    assert(game->creatures.count(false) == 3);
    say("/kill animals");
    assert(game->creatures.count(false) == 0);
    say("/difficulty peaceful");
    assert(game->rules.difficulty == Difficulty::Peaceful);
    say("/rule keep_inventory on");
    assert(game->rules.keepInventory);
    const glm::dvec3 before = game->player.feetPosition();
    say("/tp ~5 ~10 ~");
    assert(std::abs(game->player.feetPosition().x - before.x - 5.0) < 0.6);
    say("/tp 300 -250");
    assert(std::abs(game->player.feetPosition().x - 300.0) < 0.1 && std::abs(game->player.feetPosition().z + 250.0) < 0.1);
    say("/locate village");
    say("/locate crypt");
    assert(game.lastLine().starts_with("Crypt: x "));
    say("/xp 200");
    assert(game->vitals.maxHealth() > 20.0f);
    say("/weather thunder");
    say("/seed");
    assert(game.lastLine() == "Seed: 4242");
    say("/tp nan 1 1");
    assert(game.lastLine().starts_with("Usage"));
    say("/frobnicate");
    assert(game.lastLine().starts_with("Unknown command"));
    say("hello there");
    assert(game.lastLine() == "You: hello there");
    say("/rule commands off");
    say("/give diamond");
    assert(game.lastLine() == "Commands are turned off in this world.");
    game->rules.commands = true;
    assert(!completeCommand(*game, "/ga").empty() && completeCommand(*game, "/ga").front() == "gamemode");
    assert(completeCommand(*game, "/give diam").front() == "diamond");
    assert(completeCommand(*game, "/summon ").size() == kMobKinds);
    assert(game->chat.recall(-1, "") == "/give diamond");
}

void testSleepAndSave()
{
    WorldRules rules = quiet();
    rules.name = "Saved";
    Trial game(rules);
    game.run(0.3f);
    const Int3 feet = feetCell(*game);
    const std::array<PlacedBlock, 2> bed{ { { { feet.x + 2, feet.y, feet.z }, withState(Blocks::Bed, East) },
                                            { { feet.x + 3, feet.y, feet.z }, withState(Blocks::Bed, East | 4u) } } };
    game.world.setBlocks(bed);
    assert(isBed(game.world.getBlock(feet.x + 2, feet.y, feet.z)));
    game.aimAt(middle({ feet.x + 2, feet.y, feet.z }) - glm::dvec3(0.0, 0.2, 0.0));
    game->timeOfDayHours = 22.0f;
    game.run(3.2f, { .secondaryClicked = true });
    assert(game->home && game->day == 2 && game->timeOfDayHours < 7.0f);

    game->inventory.slots[7] = { Items::StoneAxe, 1, 33 };
    game->creatures.spawn(MobKind::Sheep, game->player.feetPosition() + glm::dvec3(1.0, 0.2, 1.0));
    game->drops.toss({ Items::Apple, 3, 0 }, game->player.feetPosition() + glm::dvec3(6.0, 1.0, 6.0), {});
    game->furnaceAt({ feet.x, feet.y + 5, feet.z }).fuel = { Items::Coal, 7, 0 };
    game->vitals.state.hunger = 11.0f;
    const glm::dvec3 stood = game->player.feetPosition();
    game.session.reset();
    game.open();
    assert(glm::distance(game->player.feetPosition(), stood) < 0.2);
    assert(game->inventory.slots[7] == (ItemStack{ Items::StoneAxe, 1, 33 }));
    assert(game->creatures.count(false) == 1 && game->creatures.warden());
    assert(game->drops.count() == 1 && game->furnaceAt({ feet.x, feet.y + 5, feet.z }).fuel.count == 7);
    assert(std::abs(game->vitals.state.hunger - 11.0f) < 1.1f && game->day == 2 && game->home);
    assert(isBed(game.world.getBlock(feet.x + 2, feet.y, feet.z)));

    game->hurtPlayer(500.0f, Harm::Fall);
    game->respawn();
    assert(glm::distance(game->player.feetPosition(), *game->home) < 3.0);
}

void testManyWorlds()
{
    ChunkManager world(1);
    for (int i = 0; i < 12; ++i) {
        WorldRules rules{ .name = "Seed", .seedText = std::to_string(i * 7919 + 3), .kind = static_cast<WorldKind>(i % 3) };
        const fs::path folder = WorldLibrary(root()).create(rules);
        Session session(world, folder, Engine::GraphicsSettings{});
        for (int frame = 0; frame < 45; ++frame)
            session.update(kFrame, {}, nullptr);
        const Int3 feet = feetCell(session);
        const BlockId ground = world.getBlock(feet.x, feet.y - 1, feet.z);
        assert(!isWater(world.getBlock(feet.x, feet.y, feet.z)));
        assert(blockDefinition(ground).solid);
        assert(session.vitals.state.health == 20.0f);
        assert(session.creatures.warden());
        const glm::dvec3 throne = session.creatures.warden()->body.position;
        const Int3 seat{ static_cast<int>(std::floor(throne.x)), static_cast<int>(std::floor(throne.y)),
                         static_cast<int>(std::floor(throne.z)) };
        for (int y = 0; y < 3; ++y)
            assert(world.getBlock(seat.x, seat.y + y, seat.z) == Air);
        const Ingredient logs{ .group = ItemGroup::Logs };
        world.loadAround({ floorDiv(feet.x, ChunkSize), 0, floorDiv(feet.z, ChunkSize) }, 4);
        int nearest = 1000;
        for (int z = -56; z <= 56; ++z)
            for (int x = -56; x <= 56; ++x)
                for (int y = -24; y <= 40; ++y)
                    if (std::max(std::abs(x), std::abs(z)) < nearest && logs.accepts(world.getBlock(feet.x + x, feet.y + y, feet.z + z)))
                        nearest = std::max(std::abs(x), std::abs(z));
        assert(nearest <= 56);
        const auto placed = session.locate("village");
        std::cout << "seed " << rules.seedText << " kind " << i % 3 << ": spawn y " << feet.y << ", a tree " << nearest
                  << " blocks away in " << biomeInfo(session.biomeAt(feet.x, feet.z)).name << ", village " << placed.value_or("none")
                  << "\n";
    }
}
}

int main()
{
    fs::remove_all(root());
    testMiningAndCrafting();
    testPlacingAndStations();
    testFarm();
    testDangers();
    testCombat();
    testCommands();
    testSleepAndSave();
    testManyWorlds();
    fs::remove_all(root());
    std::cout << "session smoke passed\n";
    return 0;
}
