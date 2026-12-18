// Keep assertions active in Release builds too.
#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/voxel/Blocks.hpp"
#include "engine/voxel/ChunkManager.hpp"
#include "engine/voxel/GravityBlocks.hpp"

#include <algorithm>
#include <cassert>
#include <iostream>

using namespace Engine::Voxel;

namespace {

BlockId at(const ChunkManager& world, Int3 p)
{
    return world.getBlock(p.x, p.y, p.z);
}

// Runs steps until nothing moves any more. Returns how many it took.
int settle(GravityBlocks& gravity, ChunkManager& world, const std::function<bool(Int3)>& blocked = {})
{
    int steps = 0;
    while (!gravity.idle() && steps < 500) {
        gravity.step(world, blocked);
        ++steps;
    }
    return steps;
}

// The top solid block of the column, searching down from the open air of the fixture.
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
    Int3 base{};  // An empty cell with solid ground two blocks below.

    Fixture()
    {
        stats = world.initializeStarterWorld();
        // The spawn pad is flat and clear above spawnGroundY. Work high above it, in open air.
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

// A block placed in the air falls to the ground, one block at a time, and the save has the result.
void testSandFallsToTheGround()
{
    Fixture f;
    const int groundY = groundAt(f.world, f.base.x, f.base.z, f.base.y);  // The top block of the ground.
    GravityBlocks gravity;
    assert(gravity.idle());

    const Int3 start{ f.base.x, groundY + 6, f.base.z };
    assert(f.world.setBlock(start.x, start.y, start.z, Blocks::Sand));
    gravity.notify(start);
    assert(!gravity.idle());

    assert(gravity.step(f.world) == 1);
    assert(at(f.world, start) == Air);
    assert(at(f.world, { start.x, start.y - 1, start.z }) == Blocks::Sand);  // Exactly one block per step.

    settle(gravity, f.world);
    assert(gravity.idle());
    assert(at(f.world, { start.x, groundY + 1, start.z }) == Blocks::Sand);
    for (int y = groundY + 2; y <= start.y; ++y)
        assert(at(f.world, { start.x, y, start.z }) == Air);
    assert(at(f.world, { start.x, groundY, start.z }) != Air);  // The ground was not touched.

    // The moves are edits: the sand at its resting place is saved, and the cell it left is not left as sand.
    const WorldEdits edits = f.world.edits();
    const auto* column = edits.column(floorDiv(start.x, ChunkSize), floorDiv(start.z, ChunkSize));
    assert(column);
    assert(column->at({ start.x, groundY + 1, start.z }) == Blocks::Sand);
    assert(column->at(start) == Air);
}

// A block that rests on something does not move, and a loose one next to it is not affected.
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

    // Stone does not fall, however much air is below it.
    const Int3 floating{ f.base.x + 2, f.base.y, f.base.z };
    assert(f.world.setBlock(floating.x, floating.y, floating.z, Blocks::Stone));
    gravity.notify(floating);
    assert(gravity.step(f.world) == 0);
    assert(at(f.world, floating) == Blocks::Stone);
}

// Taking away the floor of a column lets all of it fall, each block following the one below.
void testColumnFollowsItsFloor()
{
    Fixture f;
    GravityBlocks gravity;
    const int x = f.base.x + 4;
    const int z = f.base.z;
    const int groundY = groundAt(f.world, x, z, f.base.y);
    // A tower of sand on a single stone block that stands one block above the ground.
    assert(f.world.setBlock(x, groundY + 1, z, Blocks::Stone));
    for (int i = 0; i < 5; ++i)
        assert(f.world.setBlock(x, groundY + 2 + i, z, Blocks::Sand));
    gravity.notify({ x, groundY + 2, z });
    assert(gravity.step(f.world) == 0);  // All resting.
    assert(gravity.idle());

    // Break the stone: the whole tower comes down by one block, and stops on the ground.
    assert(f.world.setBlock(x, groundY + 1, z, Air));
    gravity.notify({ x, groundY + 1, z });
    settle(gravity, f.world);
    for (int i = 0; i < 5; ++i)
        assert(at(f.world, { x, groundY + 1 + i, z }) == Blocks::Sand);
    assert(at(f.world, { x, groundY + 6, z }) == Air);
}

// Sand sinks through water and replaces it.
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

// A cell that is blocked (the player in it) holds the block up until it is free.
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
    assert(!gravity.idle());  // It keeps trying.

    settle(gravity, f.world);  // The cell is free now.
    assert(at(f.world, { start.x, groundY + 1, start.z }) == Blocks::Sand);
}

// A big pile that loses its floor is moved in parts, so that no step takes long.
void testStepIsBounded()
{
    Fixture f;
    GravityBlocks gravity;
    // A plate of 12 x 12 sand, three layers thick, hanging well above the highest ground under it.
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
    // Everything ends up on the ground of its column, three layers thick.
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
            assert(at(f.world, { x, y, z }) != Air);  // Stands on the ground.
            sand += static_cast<std::size_t>(layers);
        }
    }
    assert(sand == 12 * 12 * 3);
}

// Nothing is created below the bottom of the world, and the block above the world does not matter.
void testWorldLimits()
{
    Fixture f;
    GravityBlocks gravity;
    // Bedrock layer: the block rests on the bottom of the world.
    assert(f.world.setBlock(f.base.x, WorldMinY, f.base.z, Blocks::Stone) || at(f.world, { f.base.x, WorldMinY, f.base.z }) != Air);
    gravity.notify({ f.base.x, WorldMinY, f.base.z });
    gravity.notify({ f.base.x, WorldMaxY + 5, f.base.z });
    gravity.step(f.world);
    assert(gravity.idle());
}

}  // namespace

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
