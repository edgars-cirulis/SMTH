#ifdef NDEBUG
#undef NDEBUG
#endif
#include "engine/voxel/ChunkManager.hpp"
#include "game/mobs/Creatures.hpp"
#include "game/mobs/Pathfinder.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <set>

using namespace Game;
using namespace Engine::Voxel;

namespace {
constexpr float kTick = 0.05f;
constexpr int kFloorY = 180;

struct Arena {
    ChunkManager world{ 1 };
    int x = 0;
    int z = 0;

    Arena()
    {
        const StarterWorldStats stats = world.initializeStarterWorld();
        x = stats.spawnX;
        z = stats.spawnZ;
        std::vector<PlacedBlock> floor;
        for (int dz = -14; dz <= 14; ++dz)
            for (int dx = -14; dx <= 14; ++dx)
                floor.push_back({ { x + dx, kFloorY, z + dz }, Blocks::Grass });
        world.setBlocks(floor);
    }

    glm::dvec3 at(double dx, double dz) const { return { x + 0.5 + dx, kFloorY + 1.0, z + 0.5 + dz }; }
};

Quarry playerAt(const glm::dvec3& feet)
{
    return { .feet = feet, .eyes = feet + glm::dvec3(0.0, 1.62, 0.0) };
}

Habitat midnight()
{
    return { .daylight = 0.0f, .animals = false };
}

Habitat calm()
{
    return { .monsters = false, .animals = false };
}

void testModels()
{
    for (std::size_t kind = 0; kind < kMobKinds; ++kind) {
        std::vector<Engine::Render::AvatarInstance> parts;
        const MobTraits& traits = traitsOf(static_cast<MobKind>(kind));
        appendMob(parts, static_cast<MobKind>(kind), { .heading = 0.7f }, glm::vec3(0.0f), {}, 0);
        assert(parts.size() >= 10 && parts.size() <= mobPartCount(static_cast<MobKind>(kind)));
        float lowest = 1.0e9f;
        float highest = -1.0e9f;
        for (const Engine::Render::AvatarInstance& part : parts) {
            assert(std::isfinite(part.position.x) && part.scale > 0.0f);
            const glm::quat turn(part.rotation.w, part.rotation.x, part.rotation.y, part.rotation.z);
            for (int corner = 0; corner < 8; ++corner) {
                const glm::vec3 point =
                    part.position + turn * (part.size * part.scale * glm::vec3(corner & 1, corner >> 1 & 1, corner >> 2 & 1));
                lowest = std::min(lowest, point.y);
                highest = std::max(highest, point.y);
            }
        }
        assert(std::abs(lowest) < 0.14f);
        assert(highest > static_cast<float>(traits.height) * 0.8f && highest < static_cast<float>(traits.height) * 1.75f);
        assert(findMob(traits.key) == static_cast<MobKind>(kind));
        for (std::uint32_t roll = 0; roll < 50; ++roll)
            for (const ItemStack& stack : mobLoot(static_cast<MobKind>(kind), roll, roll % 2 == 0))
                assert(isRealItem(stack.id) && stack.count > 0);
    }
}

void testPath(Arena& arena)
{
    std::vector<PlacedBlock> wall;
    for (int dz = -6; dz <= 6; ++dz)
        for (int y = 1; y <= 3; ++y)
            wall.push_back({ { arena.x + 3, kFloorY + y, arena.z + dz }, Blocks::Stone });
    arena.world.setBlocks(wall);
    const Int3 from{ arena.x, kFloorY + 1, arena.z };
    const Int3 to{ arena.x + 6, kFloorY + 1, arena.z };
    const std::vector<Int3> path = arena.world.read([&](BlockView& blocks) { return findPath(from, to, {}, blocks); });
    assert(!path.empty() && std::abs(path.back().x - to.x) <= 1 && std::abs(path.back().z - to.z) <= 1);
    assert(path.size() > 12);
    Int3 previous = from;
    for (const Int3& cell : path) {
        assert(std::abs(cell.x - previous.x) <= 1 && std::abs(cell.z - previous.z) <= 1 && std::abs(cell.y - previous.y) <= 3);
        assert(arena.world.read([&](BlockView& blocks) { return standable(cell, 2, blocks); }));
        previous = cell;
    }
    for (PlacedBlock& block : wall)
        block.id = Air;
    arena.world.setBlocks(wall);
}

void testZombie(Arena& arena)
{
    Creatures creatures(5);
    creatures.spawn(MobKind::Zombie, arena.at(9.0, 0.0));
    const Quarry player = playerAt(arena.at(0.0, 0.0));
    float hurt = 0.0f;
    int voices = 0;
    double closest = 100.0;
    for (int i = 0; i < 20 * 14; ++i) {
        const CreatureEvents events = creatures.tick(kTick, arena.world, player, midnight());
        for (const CreatureEvents::Strike& strike : events.strikes)
            hurt += strike.damage;
        voices += static_cast<int>(events.calls.size());
        closest = std::min(closest, glm::distance(creatures.all().front().body.position, player.feet));
        assert(creatures.all().front().body.position.y > kFloorY + 0.99);
    }
    assert(closest < 1.7 && hurt > 5.0f && hurt < 60.0f && voices > 0);

    Mob* mob = creatures.aimedAt(
        player.eyes, glm::normalize(glm::vec3(creatures.all().front().body.position + glm::dvec3(0.0, 1.0, 0.0) - player.eyes)), 4.0);
    assert(mob);
    int hits = 0;
    bool dropped = false;
    for (int i = 0; i < 20 * 20 && !creatures.all().empty(); ++i) {
        if (Mob* target = creatures.find(1); target && creatures.hit(*target, 5.0f, { 4.0, 3.0, 0.0 }, true))
            ++hits;
        for (const CreatureEvents::Fallen& fallen : creatures.tick(kTick, arena.world, player, midnight()).fallen) {
            assert(!dropped && fallen.byPlayer && fallen.experience > 0);
            dropped = true;
        }
    }
    assert(hits == 4 && dropped && creatures.all().empty());
}

void testSkeleton(Arena& arena)
{
    Creatures creatures(9);
    creatures.spawn(MobKind::Skeleton, arena.at(10.0, 0.0));
    const Quarry player = playerAt(arena.at(0.0, 0.0));
    int struck = 0;
    int shots = 0;
    for (int i = 0; i < 20 * 25; ++i) {
        const CreatureEvents events = creatures.tick(kTick, arena.world, player, midnight());
        struck += static_cast<int>(events.strikes.size());
        for (const CreatureEvents::Bang& bang : events.bangs)
            shots += bang.noise == CreatureEvents::Noise::Bow ? 1 : 0;
    }
    assert(shots >= 5 && struck >= shots / 3);
    assert(glm::distance(creatures.all().front().body.position, player.feet) > 3.0);
}

void testAnimals(Arena& arena)
{
    Creatures creatures(3);
    creatures.spawn(MobKind::Cow, arena.at(2.0, 0.0));
    creatures.spawn(MobKind::Cow, arena.at(4.0, 1.0));
    const Quarry far = playerAt(arena.at(-12.0, 0.0));
    const glm::dvec3 before = creatures.all()[0].body.position;
    double strayed = 0.0;
    for (int i = 0; i < 20 * 40; ++i) {
        creatures.tick(kTick, arena.world, far, calm());
        for (const Mob& mob : creatures.all())
            assert(mob.body.position.y > kFloorY + 0.9);
        strayed = std::max(strayed, glm::distance(before, creatures.all()[0].body.position));
    }
    assert(strayed > 1.5);

    for (std::uint32_t id = 1; id <= 2; ++id)
        assert(creatures.feed(*creatures.find(id), Items::WheatGrain) == Creatures::Fed::InLove);
    assert(creatures.feed(*creatures.find(1), Items::Bone) == Creatures::Fed::No);
    int births = 0;
    for (int i = 0; i < 20 * 24; ++i)
        births += creatures.tick(kTick, arena.world, far, calm()).births;
    assert(births == 1 && creatures.all().size() == 3 && creatures.all()[2].childhood > 0.0f);

    Mob* cow = creatures.find(1);
    const glm::dvec3 start = cow->body.position;
    creatures.hit(*cow, 1.0f, {}, true);
    for (int i = 0; i < 60; ++i)
        creatures.tick(kTick, arena.world, playerAt(start + glm::dvec3(-1.0, 0.0, 0.0)), calm());
    assert(glm::distance(creatures.find(1)->body.position, start) > 3.0);

    Creatures again(4);
    again.load(creatures.save());
    assert(again.all().size() == creatures.all().size());
    assert(glm::distance(again.all()[0].body.position, creatures.all()[0].body.position) < 1.0e-6);
    assert(again.all()[2].childhood > 0.0f);
    again.load("nonsense\ncow x=nan y=1 z=1\ndragon x=1 y=1 z=1\n");
    assert(again.all().size() == creatures.all().size());
}

void testWolf(Arena& arena)
{
    Creatures creatures(21);
    creatures.spawn(MobKind::Wolf, arena.at(3.0, 0.0));
    int bones = 0;
    while (!creatures.find(1)->tame && bones < 60) {
        creatures.feed(*creatures.find(1), Items::Bone);
        ++bones;
    }
    assert(creatures.find(1)->tame);
    creatures.spawn(MobKind::Zombie, arena.at(8.0, 0.0));
    creatures.find(1)->prey = 2;
    for (int i = 0; i < 20 * 30 && creatures.find(2); ++i)
        creatures.tick(kTick, arena.world, playerAt(arena.at(-2.0, 0.0)), midnight());
    assert(!creatures.find(2) && creatures.find(1));
}

void testSpawning(Arena& arena)
{
    Creatures creatures(77);
    Habitat night{ .daylight = 0.0f, .biome = [](int, int) { return Biome::Plains; } };
    const glm::dvec3 feet = arena.at(0.0, 0.0);
    Quarry player = playerAt({ feet.x, 90.0, feet.z });
    for (int i = 0; i < 20 * 90; ++i)
        creatures.tick(kTick, arena.world, player, night);
    const int monsters = creatures.count(true);
    assert(monsters > 2 && monsters < 30);
    night.difficulty = Difficulty::Peaceful;
    creatures.tick(kTick, arena.world, player, night);
    assert(creatures.count(true) == 0);
    creatures.clear();
    creatures.spawnNear(arena.world, player, night, 4);
    assert(creatures.count(false) > 2);
}

void testWarden(Arena& arena)
{
    Creatures creatures(13);
    creatures.spawn(MobKind::Warden, arena.at(5.0, 0.0));
    const Quarry player = playerAt(arena.at(0.0, 0.0));
    float hurt = 0.0f;
    for (int i = 0; i < 20 * 12; ++i)
        for (const CreatureEvents::Strike& strike : creatures.tick(kTick, arena.world, player, midnight()).strikes)
            hurt = std::max(hurt, strike.damage);
    assert(hurt >= 5.0f);
    Mob* warden = creatures.find(1);
    assert(creatures.warden() == warden);
    for (int i = 0; i < 10; ++i) {
        creatures.hit(*creatures.find(1), 12.0f, {}, true);
        for (int t = 0; t < 12; ++t)
            creatures.tick(kTick, arena.world, player, midnight());
    }
    assert(creatures.all().size() > 1);
}
}

int main()
{
    testModels();
    Arena arena;
    testPath(arena);
    testZombie(arena);
    testSkeleton(arena);
    testAnimals(arena);
    testWolf(arena);
    testSpawning(arena);
    testWarden(arena);
    std::cout << "creatures smoke passed\n";
    return 0;
}
