#ifdef NDEBUG
#undef NDEBUG
#endif
#include "engine/voxel/ChunkManager.hpp"
#include "engine/voxel/Waystones.hpp"
#include "game/Session.hpp"
#include "game/world/WorldLibrary.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <memory>
#include <set>

using namespace Game;
using namespace Engine::Voxel;
namespace fs = std::filesystem;

namespace {
constexpr float kFrame = 1.0f / 30.0f;

void reach(Skills& skills, Skill skill, int level)
{
    while (skills.level(skill) < level)
        skills.practise(skill, 5.0f);
}

void testSkills()
{
    Skills skills;
    assert(perks().size() == kBoons && skills.choicesWaiting() == 0);
    for (const Perk& perk : perks())
        assert(!skills.has(perk.boon) && !skills.choose(perk.boon) && !perk.name.empty() && !perk.text.empty());
    for (std::size_t i = 0; i < kSkills; ++i) {
        const auto skill = static_cast<Skill>(i);
        assert(skills.unlockedAt(skill, kPerkLevels[0]).size() == 1 && skills.unlockedAt(skill, kPerkLevels[1]).size() == 2 &&
               skills.unlockedAt(skill, kPerkLevels[2]).size() == 1);
    }
    assert(skills.practise(Skill::Blades, 0.0f).levels == 0 && skills.practise(Skill::Blades, -4.0f).levels == 0);
    reach(skills, Skill::Blades, 3);
    assert(skills.has(Boon::Finisher) && !skills.has(Boon::SecondWind));
    reach(skills, Skill::Blades, 7);
    assert(skills.choicesWaiting() == 1 && !skills.has(Boon::Executioner) && !skills.has(Boon::WideArc));
    assert(skills.choose(Boon::WideArc) && skills.has(Boon::WideArc));
    assert(!skills.choose(Boon::Executioner) && !skills.has(Boon::Executioner) && skills.choicesWaiting() == 0);
    reach(skills, Skill::Blades, kMostSkillLevel);
    assert(skills.practise(Skill::Blades, 1.0e9f).level == kMostSkillLevel);
    reach(skills, Skill::Mining, 5);

    Skills again;
    again.load(skills.save());
    for (std::size_t i = 0; i < kSkills; ++i)
        assert(again.level(static_cast<Skill>(i)) == skills.level(static_cast<Skill>(i)));
    for (const Perk& perk : perks())
        assert(again.has(perk.boon) == skills.has(perk.boon));
    again.load("blades=nan\nmining=-50\nchosen=vein_sense,nonsense");
    assert(again.level(Skill::Blades) == 0 && again.level(Skill::Mining) == 0 && !again.has(Boon::VeinSense));

    const auto share = [](const Skills& who, Quality least) {
        int found = 0;
        for (int i = 0; i < 1000; ++i)
            found += rollQuality(who, (static_cast<float>(i) + 0.5f) / 1000.0f) >= least ? 1 : 0;
        return found;
    };
    Skills novice;
    Skills smith;
    reach(smith, Skill::Crafting, 12);
    assert(share(novice, Quality::Fine) > 80 && share(novice, Quality::Fine) < 250 && share(novice, Quality::Masterwork) == 0);
    assert(share(smith, Quality::Fine) > 2 * share(novice, Quality::Fine) && share(smith, Quality::Masterwork) > 40);
    assert(smith.choose(Boon::FineTuning) && share(smith, Quality::Fine) == 1000);
}

void testFighter()
{
    const Skills plain;
    Fighter fighter;
    const std::optional<Blow> first = fighter.strike(ToolKind::Sword, plain, false);
    assert(first && !first->heavy && first->step == 0 && !fighter.strike(ToolKind::Sword, plain, false));
    fighter.tick(0.45f, false);
    const std::optional<Blow> second = fighter.strike(ToolKind::Sword, plain, false);
    assert(second && second->step == 1 && second->style != first->style);
    fighter.tick(0.45f, false);
    const std::optional<Blow> third = fighter.strike(ToolKind::Sword, plain, false);
    assert(third && third->step == 2 && third->power > first->power && third->stagger > first->stagger);
    fighter.tick(3.0f, false);
    assert(fighter.strike(ToolKind::Sword, plain, false)->step == 0);

    fighter = {};
    fighter.charge(0.1f);
    assert(!fighter.release(ToolKind::Sword, plain, false));
    fighter.charge(2.0f);
    assert(fighter.chargeShare() == 1.0f);
    const std::optional<Blow> heavy = fighter.release(ToolKind::Sword, plain, false);
    assert(heavy && heavy->heavy && heavy->power > 2.0f && fighter.chargeShare() == 0.0f && fighter.stamina() < 80.0f);

    fighter = {};
    float weakest = 1.0f;
    for (int i = 0; i < 1200; ++i) {
        fighter.tick(kFrame, false);
        if (const std::optional<Blow> blow = fighter.strike(ToolKind::Greatsword, plain, false))
            weakest = std::min(weakest, blow->power);
        assert(fighter.stamina() >= 0.0f && fighter.stamina() <= Fighter::kFullStamina);
    }
    assert(weakest < 0.8f);
    for (int i = 0; i < 200 && !fighter.winded(); ++i)
        fighter.runs(0.1f, plain, false);
    assert(fighter.winded() && !fighter.runs(0.1f, plain, false) && !fighter.dodge(plain, false));
    for (int i = 0; i < 40; ++i)
        fighter.tick(0.1f, false);
    assert(!fighter.winded() && fighter.dodge(plain, false) && fighter.untouchable());
    assert(fighter.defend(8.0f, false, false, plain, false).kind == Defence::Dodged);

    fighter = {};
    assert(fighter.defend(8.0f, true, true, plain, false).kind == Defence::None);
    fighter.guard(true);
    fighter.tick(0.05f, false);
    const Outcome parried = fighter.defend(8.0f, true, false, plain, false);
    assert(parried.kind == Defence::Parried && parried.damage == 0.0f && fighter.spendRiposte() > 1.0f && fighter.spendRiposte() == 1.0f);
    fighter.tick(0.5f, false);
    const Outcome blocked = fighter.defend(8.0f, true, false, plain, false);
    const Outcome shielded = fighter.defend(8.0f, true, true, plain, false);
    assert(blocked.kind == Defence::Blocked && blocked.damage > shielded.damage && blocked.damage < 8.0f);
    assert(fighter.defend(8.0f, false, true, plain, false).damage == 8.0f);
    Outcome last{ Defence::Blocked, 0.0f };
    for (int i = 0; i < 6 && last.kind == Defence::Blocked; ++i)
        last = fighter.defend(8.0f, true, true, plain, false);
    assert(last.kind == Defence::Broken && !fighter.guarding());
}

void testChronicle()
{
    Chronicle book;
    book.record(3, "Fell off a|cliff\nand lived #once");
    assert(book.discover(7, "The Golden Fields") && !book.discover(7, "Again"));
    assert(book.attune({ 10, 70, -4 }, "Vaelwatch") && !book.attune({ 10, 70, -4 }, "Vaelwatch") && book.attuned({ 10, 70, -4 }));
    assert(book.readNext() && book.pagesRead() == 1);
    book.riftsClosed = 2;
    book.riftClock = 77.0f;
    book.cryptSeen = true;
    Chronicle again;
    again.load(book.save());
    assert(again.save() == book.save() && again.deeds().size() == 1 && again.deeds()[0].day == 3 && again.riftsClosed == 2 &&
           again.cryptSeen);
    assert(again.stones()[0].heart == (Int3{ 10, 70, -4 }) && again.stones()[0].name == "Vaelwatch");
    again.load("state|999999|x|-5|2\nstone|1\nland|\ndeed|0|\n\ngarbage");
    assert(again.pagesRead() == lorePages().size() && !again.readNext() && again.riftsClosed == 0 && again.deeds().size() == 1);
    for (int i = 0; i < 400; ++i)
        again.record(i, "deed");
    assert(again.deeds().size() == Chronicle::kMostDeeds && again.deeds().back().day == 399);

    std::set<std::string> names;
    for (int x = -20; x < 20; ++x) {
        const Region region = regionAt(5, Biome::Forest, x * 448 + 9, 40);
        assert(region.name.size() > 5 && region.id == regionAt(5, Biome::BirchForest, x * 448 + 300, 90).id);
        names.insert(region.name);
        assert(waystoneName(5, x, 3).size() > 4);
    }
    assert(names.size() > 5);
}

void testQualitySurvivesSaving()
{
    const ItemStack plain{ Items::IronSword, 1, 0 };
    ItemStack master{ Items::IronSword, 1, 12, Quality::Masterwork };
    assert(decodeStack(encodeStack(master)) == master && decodeStack(encodeStack(plain)) == plain && !sameKind(plain, master));
    assert(damageOf(master) > damageOf(plain) && durabilityOf(master) > 2 * durabilityOf(plain));
    assert(stackName(master) == "Masterwork Iron Sword" && stackName(plain) == "Iron Sword");
    assert(decodeStack("oak_planks*4*0*3").quality == Quality::Common);
    Inventory pack;
    pack.add(plain);
    pack.add(master);
    assert(pack.slots[0] == plain && pack.slots[1] == master);
    SavedGame game;
    game.inventory = pack;
    game.inventory.offhand = { Items::WoodShield, 1, 9, Quality::Fine };
    assert(decodeGame(encodeGame(game)).inventory == game.inventory);
}

void testWaystoneSites()
{
    OverworldConfig config;
    config.seed = 4242;
    config.waystones = true;
    const TerrainModel& terrain = terrainModel(config);
    int found = 0;
    for (int z = -3; z <= 3; ++z) {
        for (int x = -3; x <= 3; ++x) {
            const std::optional<WaystoneSite> site = waystoneIn(config, terrain, x, z);
            if (!site)
                continue;
            ++found;
            assert(waystoneRegionOf(site->x) == x && waystoneRegionOf(site->z) == z && site->groundY > config.seaLevel);
            assert(nearWaystone(config, terrain, site->x + 3, site->z - 3, 4));
        }
    }
    assert(found >= 10);
    config.waystones = false;
    assert(!nearWaystone(config, terrain, 0, 0, 500));
}

struct Trial {
    ChunkManager world{ 1 };
    fs::path folder;
    std::unique_ptr<Session> session;

    Trial()
        : folder(WorldLibrary(fs::temp_directory_path() / "arkvion_progress_smoke")
                     .create({ .name = "Test", .seedText = "4242", .commands = true, .animals = false, .daylightCycle = false }))
    {
        open();
    }
    void open() { session = std::make_unique<Session>(world, folder, Engine::GraphicsSettings{}); }
    Session* operator->() { return session.get(); }
    void run(float seconds, const Controls& controls = {})
    {
        for (float t = 0.0f; t < seconds; t += kFrame) {
            Controls now = controls;
            if (t > 0.0f)
                now.primaryClicked = now.secondaryClicked = now.dodge = false;
            session->update(kFrame, now, nullptr);
        }
    }
    void face(const glm::dvec3& point)
    {
        const glm::dvec3 eyes = session->player.pose().position;
        const glm::dvec3 way = glm::normalize(point - eyes);
        session->player.spawn(eyes, static_cast<float>(std::atan2(way.z, way.x)), static_cast<float>(std::asin(way.y)));
    }
};

void clearArena(Trial& game)
{
    const glm::dvec3 feet = game->player.feetPosition();
    const auto cell = [](double value) { return static_cast<int>(std::floor(value + 0.01)); };
    std::vector<PlacedBlock> blocks;
    for (int z = -7; z <= 7; ++z)
        for (int x = -7; x <= 7; ++x)
            for (int y = -1; y <= 5; ++y)
                blocks.push_back({ { cell(feet.x) + x, cell(feet.y) + y, cell(feet.z) + z }, y < 0 ? Blocks::Stone : Air });
    game.world.setBlocks(blocks);
}

void testCombat()
{
    Trial game;
    game.run(1.0f);
    clearArena(game);
    game->creatures.clear();
    game->rules.monsters = false;
    game->inventory.slots[0] = { Items::IronSword, 1, 0 };
    game->inventory.selected = 0;
    const glm::dvec3 feet = game->player.feetPosition();
    Mob* cow = game->creatures.spawn(MobKind::Cow, feet + glm::dvec3(2.2, 0.0, 0.0));
    game.face(cow->body.position + glm::dvec3(0.0, 0.9, 0.0));
    game.run(0.1f, { .primaryClicked = true });
    assert(game->creatures.all().front().health < 10.0f && !game->popups.empty() && game->hitMark > 0.0f);
    assert(game->skills.level(Skill::Blades) == 0 && game->fighter.stamina() < Fighter::kFullStamina);

    game->rules.monsters = true;
    game->creatures.clear();
    game.run(1.5f);
    game->creatures.clear();
    game->creatures.summon(MobKind::Zombie, feet + glm::dvec3(1.3, 0.0, 0.0), false);
    bool parried = false;
    for (int i = 0; i < 400 && !parried; ++i) {
        const auto& all = game->creatures.all();
        const auto zombie = std::find_if(all.begin(), all.end(), [](const Mob& mob) { return mob.summoned; });
        assert(zombie != all.end() && !game->dead());
        game.face(zombie->body.position + glm::dvec3(0.0, 1.2, 0.0));
        const bool now = zombie->windup > 0.86f;
        game.run(kFrame, { .secondaryClicked = now, .secondaryHeld = now });
        parried = game->creatures.all().front().exposed > 0.5f;
        if (game->vitals.state.health < 12.0f)
            game->vitals.heal(20.0f);
    }
    assert(parried);
    const float before = game->creatures.all().front().health;
    game.face(game->creatures.all().front().body.position + glm::dvec3(0.0, 1.2, 0.0));
    game.run(0.8f, { .primaryClicked = true, .primaryHeld = true });
    game.run(0.1f);
    assert(game->creatures.all().empty() || game->creatures.all().front().health < before - 6.0f);

    game->creatures.clear();
    game.run(1.0f);
    game->inventory.slots[0] = { Items::AetherStaff, 1, 0 };
    Mob* target = game->creatures.summon(MobKind::Skeleton, feet + glm::dvec3(5.0, 0.0, 0.0), true);
    const float full = target->health;
    game.face(target->body.position + glm::dvec3(0.0, 1.2, 0.0));
    game.run(0.5f, { .primaryClicked = true });
    assert(!game->creatures.all().empty() && game->creatures.all().front().health < full &&
           full > traitsOf(MobKind::Skeleton).health * 2.0f);

    game->creatures.clear();
    const glm::dvec3 stood = game->player.feetPosition();
    game.run(0.4f, { .move = { .right = true }, .dodge = true });
    assert(glm::distance(stood, game->player.feetPosition()) > 1.6);
}

void testRiftAndStones()
{
    Trial game;
    game.run(4.5f);
    assert(!game->land.name.empty() && game->chronicle.regions().size() == 1 && game->skills.progress(Skill::Exploration).into > 0);
    const std::string first = game->land.name;

    const auto glimmer = [&] {
        const auto found = std::find_if(game->landmarks.begin(), game->landmarks.end(),
                                        [](const Landmark& mark) { return mark.kind == Landmark::Kind::Glimmer; });
        assert(found != game->landmarks.end());
        return found->place;
    };
    const glm::dvec3 stone = glimmer();
    assert(glm::distance(stone, game->player.feetPosition()) < 90.0);
    game->teleport(stone + glm::dvec3(2.6, -2.0, 0.0));
    game.run(1.0f);
    const Int3 heart{ static_cast<int>(std::floor(stone.x)), static_cast<int>(std::floor(stone.y)), static_cast<int>(std::floor(stone.z)) };
    assert(game.world.getBlock(heart.x, heart.y, heart.z) == Blocks::Waystone);
    game.face({ heart.x + 0.9, heart.y + 0.5, heart.z + 0.5 });
    game.run(0.2f);
    assert(game->promptFor() == "Touch the waystone" && !game->mayTravel());
    game.run(0.2f, { .secondaryClicked = true, .secondaryHeld = true });
    assert(game->chronicle.attuned(heart) && game->takePage() == BookPage::Story && game->chronicle.pagesRead() == 1 && game->mayTravel());
    game.run(1.2f);
    assert(glm::distance(glimmer(), stone) > 60.0);

    game->teleport(game->spawnPoint());
    game.run(1.0f);
    clearArena(game);
    assert(!game->mayTravel() && !game->travel(0));
    game->give({ Items::DiamondSword, 1, 0, Quality::Masterwork });
    game->rules.difficulty = Difficulty::Easy;
    game->creatures.clear();
    assert(!game->rift.open());
    bool opened = false;
    for (int i = 0; i < 20 && !opened; ++i)
        opened = game->openRift(true);
    assert(opened && game->rift.open() && !game->openRift(true));
    game.run(2.0f);
    assert(game->rift.dangerous());
    bool champion = false;
    for (int i = 0; i < 4000 && game->rift.open(); ++i) {
        game->vitals.heal(40.0f);
        for (const Mob& mob : std::vector<Mob>(game->creatures.all())) {
            champion |= mob.champion;
            if (mob.summoned && mob.alive() && i % 20 == 0)
                if (Mob* real = game->creatures.find(mob.id))
                    game->creatures.hit(*real, 500.0f, {}, true);
        }
        game.run(kFrame);
    }
    assert(!game->rift.open() && champion && game->chronicle.riftsClosed == 1);
    const auto& deeds = game->chronicle.deeds();
    assert(std::any_of(deeds.begin(), deeds.end(), [](const Deed& deed) { return deed.text == "Closed a rift"; }));

    game->practise(Skill::Guard, 5000.0f);
    game->choosePerk(Boon::LongParry);
    assert(game->skills.has(Boon::LongParry));
    game.session.reset();
    game.open();
    assert(game->skills.has(Boon::LongParry) && game->chronicle.attuned(heart) && game->chronicle.riftsClosed == 1);
    assert(game->chronicle.regions().front().name == first && game->rules.waystones);
    game.run(4.0f);
    assert(game->travel(0) || !game->mayTravel());
}
}

int main()
{
    fs::remove_all(fs::temp_directory_path() / "arkvion_progress_smoke");
    testSkills();
    testFighter();
    testChronicle();
    testQualitySurvivesSaving();
    testWaystoneSites();
    testCombat();
    testRiftAndStones();
    fs::remove_all(fs::temp_directory_path() / "arkvion_progress_smoke");
    std::cout << "progress smoke passed\n";
}
