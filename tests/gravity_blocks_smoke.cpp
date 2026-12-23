#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/voxel/Blocks.hpp"
#include "engine/voxel/ChunkManager.hpp"
#include "engine/voxel/GravityBlocks.hpp"

#include "TempWorld.hpp"

#include <algorithm>
#include <cassert>
#include <iostream>

using namespace Engine::Voxel;

namespace {
BlockId at(const ChunkManager& world, Int3 p)
{
    return world.getBlock(p.x, p.y, p.z);
}

int settle(GravityBlocks& gravity, ChunkManager& world, const std::function<bool(Int3)>& blocked = {})
{
    int steps = 0;
    while (!gravity.idle() && steps < 500) {
        gravity.step(world, blocked);
        ++steps;
    }
    return steps;
}

int groundAt(const ChunkManager& world, int x, int z, int from)
{
    for (int y = from; y > WorldMinY; --y)
        if (world.getBlock(x, y, z) != Air)
            return y;
    return WorldMinY;
}

struct Fixture {
    ChunkManager world{ 1 };
    StarterWorldStats stats;
    Int3 base{};

    Fixture()
    {
        stats = world.initializeStarterWorld();
        base = { stats.spawnX, stats.spawnGroundY + 20, stats.spawnZ };
        for (int dy = -1; dy <= 12; ++dy)
            assert(world.getBlock(base.x, base.y + dy, base.z) == Air);
    }
};

void testBlocksHaveGravity()
{
    assert(blockDefinition(Blocks::Sand).affectedByGravity);
    assert(blockDefinition(Blocks::RedSand).affectedByGravity);
    assert(blockDefinition(Blocks::Gravel).affectedByGravity);
    assert(!blockDefinition(Blocks::Stone).affectedByGravity);
    assert(!blockDefinition(Blocks::Dirt).affectedByGravity);
    assert(!blockDefinition(Air).affectedByGravity);
}

void testSandFallsToTheGround()
{
    Testing::TempFolder folder("csos_gravity_blocks_world");
    WorldStorage storage(folder.path());
    Fixture f;
    f.world.setStorage(&storage);
    const int groundY = groundAt(f.world, f.base.x, f.base.z, f.base.y);
    GravityBlocks gravity;
    assert(gravity.idle());

    const Int3 start{ f.base.x, groundY + 6, f.base.z };
    assert(f.world.setBlock(start.x, start.y, start.z, Blocks::Sand));
    gravity.notify(start);
    assert(!gravity.idle());

    assert(gravity.step(f.world) == 1);
    assert(at(f.world, start) == Air);
    assert(at(f.world, { start.x, start.y - 1, start.z }) == Blocks::Sand);

    settle(gravity, f.world);
    assert(gravity.idle());
    assert(at(f.world, { start.x, groundY + 1, start.z }) == Blocks::Sand);
    for (int y = groundY + 2; y <= start.y; ++y)
        assert(at(f.world, { start.x, y, start.z }) == Air);
    assert(at(f.world, { start.x, groundY, start.z }) != Air);

    assert(f.world.unsavedColumns() > 0);
    assert(f.world.saveModifiedColumns() == 0);
    assert(storage.flush());
    assert(Testing::savedBlock(storage, start.x, groundY + 1, start.z) == Blocks::Sand);
    assert(Testing::savedBlock(storage, start.x, start.y, start.z) == Air);
}

void testRestingBlocksStay()
{
    Fixture f;
    GravityBlocks gravity;
    const int groundY = groundAt(f.world, f.base.x, f.base.z, f.base.y);
    const Int3 resting{ f.base.x, groundY + 1, f.base.z };
    assert(f.world.setBlock(resting.x, resting.y, resting.z, Blocks::Gravel));
    gravity.notify(resting);
    assert(gravity.step(f.world) == 0);
    assert(gravity.idle());
    assert(at(f.world, resting) == Blocks::Gravel);

    const Int3 floating{ f.base.x + 2, f.base.y, f.base.z };
    assert(f.world.setBlock(floating.x, floating.y, floating.z, Blocks::Stone));
    gravity.notify(floating);
    assert(gravity.step(f.world) == 0);
    assert(at(f.world, floating) == Blocks::Stone);
}

void testColumnFollowsItsFloor()
{
    Fixture f;
    GravityBlocks gravity;
    const int x = f.base.x + 4;
    const int z = f.base.z;
    const int groundY = groundAt(f.world, x, z, f.base.y);
    assert(f.world.setBlock(x, groundY + 1, z, Blocks::Stone));
    for (int i = 0; i < 5; ++i)
        assert(f.world.setBlock(x, groundY + 2 + i, z, Blocks::Sand));
    gravity.notify({ x, groundY + 2, z });
    assert(gravity.step(f.world) == 0);
    assert(gravity.idle());

    assert(f.world.setBlock(x, groundY + 1, z, Air));
    gravity.notify({ x, groundY + 1, z });
    settle(gravity, f.world);
    for (int i = 0; i < 5; ++i)
        assert(at(f.world, { x, groundY + 1 + i, z }) == Blocks::Sand);
    assert(at(f.world, { x, groundY + 6, z }) == Air);
}

void testSandSinksThroughWater()
{
    Fixture f;
    GravityBlocks gravity;
    const int x = f.base.x + 6;
    const int z = f.base.z + 1;
    const int groundY = groundAt(f.world, x, z, f.base.y);
    assert(f.world.setBlock(x, groundY + 1, z, Blocks::Stone));
    assert(f.world.setBlock(x, groundY + 2, z, Blocks::Water));
    assert(f.world.setBlock(x, groundY + 3, z, Blocks::Sand));
    gravity.notify({ x, groundY + 3, z });
    settle(gravity, f.world);
    assert(at(f.world, { x, groundY + 2, z }) == Blocks::Sand);
    assert(at(f.world, { x, groundY + 3, z }) == Air);
}

void testBlockedCellHoldsTheBlock()
{
    Fixture f;
    GravityBlocks gravity;
    const int groundY = groundAt(f.world, f.base.x - 3, f.base.z, f.base.y);
    const Int3 start{ f.base.x - 3, groundY + 3, f.base.z };
    assert(f.world.setBlock(start.x, start.y, start.z, Blocks::Sand));
    gravity.notify(start);

    const Int3 below{ start.x, start.y - 1, start.z };
    const auto occupied = [&](Int3 cell) { return cell == below; };
    for (int i = 0; i < 5; ++i)
        assert(gravity.step(f.world, occupied) == 0);
    assert(at(f.world, start) == Blocks::Sand);
    assert(!gravity.idle());

    settle(gravity, f.world);
    assert(at(f.world, { start.x, groundY + 1, start.z }) == Blocks::Sand);
}

void testStepIsBounded()
{
    Fixture f;
    GravityBlocks gravity;
    int highest = WorldMinY;
    for (int dz = 0; dz < 12; ++dz)
        for (int dx = 0; dx < 12; ++dx)
            highest = std::max(highest, groundAt(f.world, f.base.x + 10 + dx, f.base.z + dz, f.base.y));
    for (int dz = 0; dz < 12; ++dz)
        for (int dx = 0; dx < 12; ++dx)
            for (int dy = 0; dy < 3; ++dy) {
                const Int3 p{ f.base.x + 10 + dx, highest + 5 + dy, f.base.z + dz };
                assert(at(f.world, p) == Air);
                assert(f.world.setBlock(p.x, p.y, p.z, Blocks::Sand));
                gravity.notify(p);
            }
    assert(gravity.step(f.world) <= GravityBlocks::kMovesPerStep);
    assert(!gravity.idle());
    settle(gravity, f.world);
    assert(gravity.idle());
    std::size_t sand = 0;
    for (int dz = 0; dz < 12; ++dz) {
        for (int dx = 0; dx < 12; ++dx) {
            const int x = f.base.x + 10 + dx;
            const int z = f.base.z + dz;
            int layers = 0;
            int y = f.base.y + 4;
            while (at(f.world, { x, y, z }) == Air)
                --y;
            while (at(f.world, { x, y, z }) == Blocks::Sand) {
                ++layers;
                --y;
            }
            assert(layers == 3);
            assert(at(f.world, { x, y, z }) != Air);
            sand += static_cast<std::size_t>(layers);
        }
    }
    assert(sand == 12 * 12 * 3);
}

void testWorldLimits()
{
    Fixture f;
    GravityBlocks gravity;
    assert(f.world.setBlock(f.base.x, WorldMinY, f.base.z, Blocks::Stone) || at(f.world, { f.base.x, WorldMinY, f.base.z }) != Air);
    gravity.notify({ f.base.x, WorldMinY, f.base.z });
    gravity.notify({ f.base.x, WorldMaxY + 5, f.base.z });
    gravity.step(f.world);
    assert(gravity.idle());
}
}

int main()
{
    testBlocksHaveGravity();
    testSandFallsToTheGround();
    testRestingBlocksStay();
    testColumnFollowsItsFloor();
    testSandSinksThroughWater();
    testBlockedCellHoldsTheBlock();
    testStepIsBounded();
    testWorldLimits();
    std::cout << "gravity_blocks_smoke passed\n";
    return 0;
}
