#ifdef NDEBUG
#undef NDEBUG
#endif
#include "engine/voxel/WorldGenerator.hpp"
#include "engine/voxel/WorldStorage.hpp"
#include "game/world/SavedGame.hpp"
#include "game/world/WorldLibrary.hpp"

#include <cassert>
#include <filesystem>
#include <iostream>
#include <set>

using namespace Game;

namespace {
void testSeeds()
{
    assert(seedFromText("12345") == 12345u);
    assert(seedFromText("  12345 ") == 12345u);
    assert(seedFromText("-1") == 0xffffffffu);
    assert(seedFromText("hello") == seedFromText("hello"));
    assert(seedFromText("hello") != seedFromText("Hello"));
    assert(seedFromText("99999999999") != 0u);
    std::set<std::string> random;
    for (int i = 0; i < 20; ++i)
        random.insert(randomSeedText());
    assert(random.size() > 15);
}

SavedGame busyGame()
{
    SavedGame game;
    game.rules = { .name = "Kalnu pils",
                   .seedText = "abc = 1",
                   .mode = GameMode::Survival,
                   .difficulty = Difficulty::Hard,
                   .kind = WorldKind::Islands,
                   .villages = false,
                   .commands = true,
                   .keepInventory = true,
                   .dayMinutes = 40 };
    game.vitals = { .health = 13.5f, .hunger = 7.0f, .saturation = 1.5f, .exhaustion = 2.25f, .air = 0.5f, .experience = 321 };
    game.inventory.slots[0] = { Items::IronPickaxe, 1, 77 };
    game.inventory.slots[35] = { Items::Coal, 42, 0 };
    game.inventory.armor[1] = { Items::LeatherTunic, 1, 3 };
    game.inventory.selected = 4;
    game.home = glm::dvec3(-120.5, 70.0, 4000.25);
    game.day = 9;
    game.goals = { "wood", "table" };
    game.statistics = { .playSeconds = 1234.5, .blocksMined = 99, .monstersSlain = 7, .deaths = 2, .distance = 5000.5 };
    return game;
}

void testRoundTrip()
{
    const SavedGame game = busyGame();
    const SavedGame back = decodeGame(encodeGame(game));
    assert(back.rules == game.rules);
    assert(back.vitals == game.vitals);
    assert(back.inventory == game.inventory);
    assert(back.home == game.home);
    assert(back.day == 9 && back.goals == game.goals && back.statistics == game.statistics);

    const SavedGame old = decodeGame("");
    assert(old.rules.mode == GameMode::Creative && old.rules.commands);
    const SavedGame damaged = decodeGame("mode=what\nhealth=nan\nhunger=900\npack=zzz*4,coal*999\nselected=77\nday=-4\nexperience=-3");
    assert(damaged.vitals.health == 20.0f && damaged.vitals.hunger == 20.0f && damaged.vitals.experience == 0);
    assert(damaged.inventory.slots[0].empty() && damaged.inventory.slots[1].count == 64);
    assert(damaged.inventory.selected < kHotbarSize && damaged.day == 1);
}

void testLibrary()
{
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "arkvion_worlds_smoke";
    fs::remove_all(root);
    const WorldLibrary library(root);
    assert(library.list().empty());
    const fs::path first = library.create({ .name = "First World", .seedText = "77" });
    const fs::path second = library.create({ .name = "First World", .seedText = "", .hardcore = true });
    assert(first != second);
    std::vector<WorldEntry> worlds = library.list();
    assert(worlds.size() == 2);
    for (const WorldEntry& entry : worlds) {
        assert(entry.playable && entry.rules.name == "First World" && !entry.rules.seedText.empty());
        assert(entry.seed == seedFromText(entry.rules.seedText));
        if (entry.folder == second)
            assert(entry.rules.hardcore && entry.rules.difficulty == Difficulty::Hard && !entry.rules.commands);
    }
    assert(library.rename(worlds[0], "Renamed"));
    worlds = library.list();
    assert(worlds[0].rules.name == "Renamed" || worlds[1].rules.name == "Renamed");
    assert(library.remove(worlds[0]));
    assert(library.list().size() == 1);

    WorldEntry outside;
    outside.folder = fs::temp_directory_path();
    assert(!library.remove(outside));
    assert(fs::exists(fs::temp_directory_path()));

    Engine::Voxel::WorldStorage storage(library.list().front().folder);
    Engine::Voxel::LevelData level = *storage.readLevel();
    level.game = encodeGame(busyGame());
    level.player = Engine::Voxel::PlayerState{ .x = 1.0, .y = 70.0, .z = 2.0, .hotbar = {} };
    storage.writeLevel(level);
    assert(storage.flush());
    const std::optional<Engine::Voxel::LevelData> back = storage.readLevel();
    assert(back && back->game == level.game && back->player && back->player->z == 2.0);
    fs::remove_all(root);
}
}

int main()
{
    testSeeds();
    testRoundTrip();
    testLibrary();
    std::cout << "worlds smoke passed\n";
    return 0;
}
