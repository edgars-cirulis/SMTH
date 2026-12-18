// Keep assertions active in Release builds too.
#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/voxel/Blocks.hpp"
#include "engine/voxel/ChunkManager.hpp"
#include "engine/voxel/FluidSimulation.hpp"
#include "engine/voxel/Fluids.hpp"

#include <algorithm>
#include <cassert>
#include <cstdlib>
#include <iostream>

using namespace Engine::Voxel;

namespace {

BlockId at(const ChunkManager& world, int x, int y, int z)
{
    return world.getBlock(x, y, z);
}

// One game tick of the water: what changed since the last one is passed on, then the water moves if it is
// time, like the game does.
std::size_t tick(FluidSimulation& fluids, ChunkManager& world)
{
    for (const Int3 changed : world.takeChanges())
        fluids.notify(changed);
    return fluids.step(world);
}

// Ticks until the water has come to rest. Returns how many ticks it took.
int settle(FluidSimulation& fluids, ChunkManager& world, int limit = 4000)
{
    int ticks = 0;
    while (ticks < limit) {
        tick(fluids, world);
        ++ticks;
        if (fluids.idle() && world.takeChanges().empty())
            break;
    }
    return ticks;
}

// Puts a block in the world and tells the simulation, the way the game does with what takeChanges returns.
void edit(ChunkManager& world, FluidSimulation& fluids, int x, int y, int z, BlockId id)
{
    assert(world.setBlock(x, y, z, id));
    for (const Int3 changed : world.takeChanges())
        fluids.notify(changed);
}

// A flat arena high above the starter world: a floor of stone, with open air above it.
struct Arena {
    ChunkManager world{ 1 };
    FluidSimulation fluids;
    int x0 = 0;  // The middle of the floor.
    int y0 = 0;  // The level just above the floor: the air the water runs in.
    int z0 = 0;
    static constexpr int kRadius = 12;
    static constexpr int kThickness = 4;

    Arena()
    {
        const StarterWorldStats stats = world.initializeStarterWorld();
        x0 = stats.spawnX;
        z0 = stats.spawnZ;
        y0 = stats.spawnGroundY + 24;
        for (int z = z0 - kRadius - 1; z <= z0 + kRadius + 1; ++z) {
            for (int x = x0 - kRadius - 1; x <= x0 + kRadius + 1; ++x) {
                // The columns around the floor must be loaded, or the water treats them as walls.
                assert(world.isColumnLoaded(floorDiv(x, ChunkSize), floorDiv(z, ChunkSize)));
                for (int y = y0 - kThickness; y < y0; ++y)
                    world.setBlock(x, y, z, Blocks::Stone, ChunkManager::LightUpdate::Later);
                // Whatever the starter world has there is cleared; nothing is reported when it was air already.
                for (int y = y0; y <= y0 + 10; ++y)
                    world.setBlock(x, y, z, Air, ChunkManager::LightUpdate::Later);
            }
        }
        world.updateLight();
        world.takeChanges();
    }

    BlockId block(int dx, int dy, int dz) const { return at(world, x0 + dx, y0 + dy, z0 + dz); }
    void put(int dx, int dy, int dz, BlockId id) { edit(world, fluids, x0 + dx, y0 + dy, z0 + dz, id); }

    int waterCells() const
    {
        int count = 0;
        for (int dz = -kRadius; dz <= kRadius; ++dz)
            for (int dx = -kRadius; dx <= kRadius; ++dx)
                for (int dy = -kThickness; dy <= 10; ++dy)
                    if (isWater(block(dx, dy, dz)))
                        ++count;
        return count;
    }
};

void testIdsAndHelpers()
{
    assert(isWater(Blocks::Water) && isWaterSource(Blocks::Water) && waterAmount(Blocks::Water) == 8);
    assert(isWater(Blocks::FallingWater) && !isWaterSource(Blocks::FallingWater));
    for (int amount = 1; amount <= 7; ++amount) {
        const BlockId id = flowingWater(amount);
        assert(isWater(id) && !isWaterSource(id) && waterAmount(id) == amount);
        assert(isRegisteredBlock(id));
        assert(!blockDefinition(id).solid);
    }
    assert(!isWater(Air) && !isWater(Blocks::Stone) && waterAmount(Blocks::Stone) == 0);
    assert(flowingWater(3, true) == Blocks::FallingWater);
}

// A source on the floor spreads over the floor, one level less with every block, and stops after seven.
void testSourceSpreadsSevenBlocks()
{
    Arena a;
    a.put(0, 0, 0, Blocks::Water);
    settle(a.fluids, a.world);
    assert(a.fluids.idle());

    assert(a.block(0, 0, 0) == Blocks::Water);
    for (int d = 1; d <= 7; ++d) {
        for (const int sign : { -1, 1 }) {
            assert(a.block(sign * d, 0, 0) == flowingWater(8 - d));
            assert(a.block(0, 0, sign * d) == flowingWater(8 - d));
        }
    }
    assert(a.block(8, 0, 0) == Air && a.block(0, 0, -8) == Air);
    // The corners of the diamond: the distance is counted in blocks walked, not in a straight line.
    assert(a.block(3, 0, 3) == flowingWater(2));
    assert(a.block(4, 0, 4) == Air);
    // Nothing went up, and nothing went through the floor.
    assert(a.block(0, 1, 0) == Air && a.block(3, 1, 0) == Air);
    assert(a.block(0, -1, 0) == Blocks::Stone);
}

// Taking the source away dries the water up, one level at a time, until none is left.
void testWaterDriesUp()
{
    Arena a;
    a.put(0, 0, 0, Blocks::Water);
    settle(a.fluids, a.world);
    assert(a.waterCells() > 20);

    a.put(0, 0, 0, Air);
    // The water does not vanish at once: the block next to the source sees it first, and it takes more moves
    // for the rest to follow.
    for (int i = 0; i < FluidSimulation::kTicksPerFlow; ++i)
        tick(a.fluids, a.world);
    assert(a.block(7, 0, 0) == flowingWater(1));
    settle(a.fluids, a.world);
    assert(a.waterCells() == 0);
}

// A source beside a hole in the ground fills it. This is the case that was missing: dig next to a lake.
void testLakeFillsADugHole()
{
    Arena a;
    // A lake three deep, 9 x 9, cut into the floor, filled with sources.
    for (int dz = -4; dz <= 4; ++dz) {
        for (int dx = -4; dx <= 4; ++dx) {
            for (int dy = -3; dy <= -1; ++dy)
                assert(a.world.setBlock(a.x0 + dx, a.y0 + dy, a.z0 + dz, Blocks::Water, ChunkManager::LightUpdate::Later));
            a.world.setBlock(a.x0 + dx, a.y0 - 1, a.z0 + dz, Blocks::Water, ChunkManager::LightUpdate::Later);
        }
    }
    a.world.updateLight();
    a.world.takeChanges();
    // The lake surface is at the level of the floor's top: y0 - 1 is the top row of water.
    assert(a.block(0, -1, 0) == Blocks::Water && a.block(5, -1, 0) == Blocks::Stone);

    // Digging the shore at the level of the surface fills the hole with water that runs in from the lake.
    a.put(5, -1, 0, Air);
    settle(a.fluids, a.world);
    assert(isWater(a.block(5, -1, 0)));
    assert(a.block(5, -1, 0) == flowingWater(7));

    // A tunnel into the shore fills as far as the water reaches, a level less with every block.
    a.put(6, -1, 0, Air);
    a.put(7, -1, 0, Air);
    settle(a.fluids, a.world);
    assert(a.block(6, -1, 0) == flowingWater(6));
    assert(a.block(7, -1, 0) == flowingWater(5));

    // A hole under the surface, with stone over it, fills too.
    a.put(5, -2, 2, Air);
    settle(a.fluids, a.world);
    assert(isWater(a.block(5, -2, 2)));

    // A hole beside the lake whose roof is gone: water above it, so it fills with falling water.
    a.put(-5, -2, 0, Air);
    a.put(-5, -1, 0, Air);
    settle(a.fluids, a.world);
    assert(isWater(a.block(-5, -2, 0)) && isWater(a.block(-5, -1, 0)));

    // The lake itself did not lose any water.
    assert(a.block(0, -1, 0) == Blocks::Water && a.block(0, -3, 0) == Blocks::Water);
    assert(a.fluids.idle());
}

// Water that is dug away from a lake is still a hole: breaking the block does not empty the lake.
void testBreakingTheShoreDoesNotDrainALargeLake()
{
    Arena a;
    for (int dz = -3; dz <= 3; ++dz)
        for (int dx = -3; dx <= 3; ++dx)
            a.world.setBlock(a.x0 + dx, a.y0 - 1, a.z0 + dz, Blocks::Water, ChunkManager::LightUpdate::Later);
    a.world.updateLight();
    a.world.takeChanges();
    a.put(4, -1, 0, Air);
    a.put(5, -1, 0, Air);
    settle(a.fluids, a.world);
    int sources = 0;
    for (int dz = -3; dz <= 3; ++dz)
        for (int dx = -3; dx <= 3; ++dx)
            sources += a.block(dx, -1, dz) == Blocks::Water ? 1 : 0;
    assert(sources == 49);
}

// Two sources with a gap between them on solid ground make the gap a source: pools fill up and stay full.
void testInfiniteSource()
{
    Arena a;
    a.put(-1, 0, 0, Blocks::Water);
    a.put(1, 0, 0, Blocks::Water);
    settle(a.fluids, a.world);
    assert(a.block(0, 0, 0) == Blocks::Water);

    // So taking one away does not drain it: the middle block stays a source.
    a.put(-1, 0, 0, Air);
    settle(a.fluids, a.world);
    assert(a.block(0, 0, 0) == Blocks::Water);
    assert(a.block(1, 0, 0) == Blocks::Water);

    // A single source beside a gap does not do it.
    Arena b;
    b.put(1, 0, 0, Blocks::Water);
    settle(b.fluids, b.world);
    assert(b.block(0, 0, 0) == flowingWater(7));

    // Over air, two sources do not make a source (the water would have nothing to stand on).
    Arena c;
    for (int dx = -1; dx <= 1; ++dx)
        c.put(dx, -1, 0, Air);
    c.put(-1, 0, 0, Blocks::Water);
    c.put(1, 0, 0, Blocks::Water);
    settle(c.fluids, c.world, 400);
    assert(c.block(0, 0, 0) != Blocks::Water);
}

// Water over air falls, and spreads where it lands.
void testWaterFallsAndSpreadsOnLanding()
{
    Arena a;
    // A source with stone on its four sides (otherwise it spreads at its own level too, and falls from there).
    a.put(1, 6, 0, Blocks::Stone);
    a.put(-1, 6, 0, Blocks::Stone);
    a.put(0, 6, 1, Blocks::Stone);
    a.put(0, 6, -1, Blocks::Stone);
    a.put(0, 6, 0, Blocks::Water);
    settle(a.fluids, a.world);
    for (int dy = 0; dy <= 5; ++dy)
        assert(a.block(0, dy, 0) == Blocks::FallingWater);
    assert(a.block(0, 6, 0) == Blocks::Water);
    // It spreads over the floor from where it landed.
    assert(a.block(1, 0, 0) == flowingWater(7));
    assert(a.block(7, 0, 0) == flowingWater(1));
    assert(a.block(8, 0, 0) == Air);
    // And not on the way down: the column stays one block wide.
    assert(a.block(1, 3, 0) == Air);

    // Cutting the top off makes the whole column fall away.
    a.put(0, 6, 0, Air);
    settle(a.fluids, a.world);
    assert(a.waterCells() == 0);

    // A source in the open air spreads at its own level as well, and falls over the edge of that: it makes
    // a fan, as it does in the game.
    Arena b;
    b.put(0, 4, 0, Blocks::Water);
    settle(b.fluids, b.world);
    assert(b.block(1, 4, 0) == flowingWater(7));
    assert(b.block(1, 3, 0) == Blocks::FallingWater);
    assert(b.block(0, 0, 0) == Blocks::FallingWater);
    assert(b.fluids.idle());
}

// The water takes the way to a drop when there is one near, and goes everywhere when there is not.
void testWaterSeeksTheNearestDrop()
{
    Arena a;
    // A hole in the floor three blocks east, all the way through to the ground.
    for (int dy = -a.kThickness; dy < 0; ++dy)
        a.world.setBlock(a.x0 + 3, a.y0 + dy, a.z0, Air, ChunkManager::LightUpdate::Later);
    a.world.updateLight();
    a.world.takeChanges();
    a.put(0, 0, 0, Blocks::Water);
    settle(a.fluids, a.world);
    // East of the source is wet, and the hole is where the water goes. The sides where there is no hole
    // within reach stay dry until the water has gone through.
    assert(isWater(a.block(1, 0, 0)));
    assert(isWater(a.block(2, 0, 0)));
    assert(a.block(-1, 0, 0) == Air);
    assert(a.block(0, 0, 1) == Air && a.block(0, 0, -1) == Air);
    assert(a.block(3, -1, 0) == Blocks::FallingWater || isWater(a.block(3, -1, 0)));

    // With no drop in reach the water goes everywhere.
    Arena b;
    for (int dy = -b.kThickness; dy < 0; ++dy)
        b.world.setBlock(b.x0 + 9, b.y0 + dy, b.z0, Air, ChunkManager::LightUpdate::Later);
    b.world.updateLight();
    b.world.takeChanges();
    b.put(0, 0, 0, Blocks::Water);
    settle(b.fluids, b.world);
    assert(isWater(b.block(-1, 0, 0)) && isWater(b.block(0, 0, 1)) && isWater(b.block(0, 0, -1)));
}

// Placing a block in flowing water pushes it out, and water cut off from its source goes away.
void testBlockInTheWay()
{
    Arena a;
    a.put(0, 0, 0, Blocks::Water);
    settle(a.fluids, a.world);
    assert(a.block(3, 0, 0) == flowingWater(5));

    // A wall across the flow: the water behind it has nothing to feed it and dries up.
    for (int dz = -8; dz <= 8; ++dz)
        a.put(2, 0, dz, Blocks::Stone);
    settle(a.fluids, a.world);
    assert(a.block(1, 0, 0) == flowingWater(7));
    for (int d = 3; d <= 7; ++d)
        assert(a.block(d, 0, 0) == Air);
}

// A block that is not loaded, or the world's edge, is a wall: nothing leaks into it and nothing crashes.
void testUnloadedColumnsAreWalls()
{
    ChunkManager world{ 1 };
    world.initializeStarterWorld();
    FluidSimulation fluids;
    // Far from anything that was loaded.
    fluids.notify({ 100000, 70, 100000 });
    fluids.notify({ 0, WorldMinY, 0 });
    fluids.notify({ 0, WorldMaxY, 0 });
    settle(fluids, world, 100);
    assert(fluids.idle());
    assert(world.getBlockOr(100000, 70, 100000, Blocks::Stone) == Blocks::Stone);
    // A position outside the height range is ignored.
    fluids.notify({ 0, WorldMaxY + 5, 0 });
    fluids.notify({ 0, WorldMinY - 5, 0 });
    assert(fluids.idle());
}

// Water at the edge of the loaded world has made-up surroundings, so it waits instead of flowing into the
// unknown or being forgotten; away from the edge it flows at once.
void testWaterWaitsForUnloadedNeighbours()
{
    ChunkManager world{ 1 };
    const StarterWorldStats stats = world.initializeStarterWorld();
    int cx = floorDiv(stats.spawnX, ChunkSize);
    const int cz = floorDiv(stats.spawnZ, ChunkSize);
    while (world.isColumnLoaded(cx + 1, cz))
        ++cx;
    const int x = cx * ChunkSize + ChunkSize - 1;  // The last block of the last column: next to nothing.
    const int z = cz * ChunkSize + 8;
    const int y = stats.spawnGroundY + 40;
    FluidSimulation fluids;
    assert(world.setBlock(x, y, z, Blocks::Water));
    for (const Int3 changed : world.takeChanges())
        fluids.notify(changed);
    for (int ticks = 0; ticks < 200; ++ticks)
        tick(fluids, world);
    // Nothing flowed, and nothing was lost: the source is still waiting.
    assert(world.getBlock(x, y, z) == Blocks::Water);
    assert(world.getBlock(x - 1, y, z) == Air && world.getBlock(x, y - 1, z) == Air);
    assert(fluids.idle() && fluids.deferred() == 1);
}

// What the simulation does is reported as changes, so that the light, the meshes and the save follow.
void testChangesAreReportedAndSaved()
{
    Arena a;
    assert(a.world.takeChanges().empty());
    a.put(0, 0, 0, Blocks::Water);
    // The game passes the changes on every tick; the log has everything the water did.
    std::size_t reported = 0;
    for (int ticks = 0; ticks < 4000; ++ticks) {
        const std::vector<Int3> changes = a.world.takeChanges();
        reported += changes.size();
        for (const Int3 changed : changes)
            a.fluids.notify(changed);
        a.fluids.step(a.world);
        if (a.fluids.idle() && a.world.takeChanges().empty())
            break;
    }
    assert(reported > 20);
    assert(a.world.takeChanges().empty());
    // The moves of the water were edits like any other: they are in the save.
    const WorldEdits edits = a.world.edits();
    const auto* column = edits.column(floorDiv(a.x0, ChunkSize), floorDiv(a.z0, ChunkSize));
    assert(column);
    assert(column->at({ a.x0 + 1, a.y0, a.z0 }) == flowingWater(7));
}

// A flood is spread over several moves instead of one hitch.
void testWorkPerMoveIsBounded()
{
    Arena a;
    // 30 sources side by side, each looked at, and the water spreads on all sides of the row.
    for (int dx = -12; dx <= 12; ++dx)
        for (int dz = -2; dz <= 2; ++dz)
            a.put(dx, 0, dz, Blocks::Water);
    std::size_t most = 0;
    int ticks = 0;
    while (!a.fluids.idle() && ticks < 4000) {
        most = std::max(most, tick(a.fluids, a.world));
        ++ticks;
    }
    assert(a.fluids.idle());
    // A move that touched more than the budget would have hitched.
    assert(most <= FluidSimulation::kCellsPerFlow * 8);
    assert(a.waterCells() > 125);
}

// Where the water runs: the flow vector points down the slope, and water standing still does not push.
void testFlowVectors()
{
    Arena a;
    a.put(0, 0, 0, Blocks::Water);
    settle(a.fluids, a.world);
    const auto blockAt = [&](int x, int y, int z) { return a.world.getBlock(x, y, z); };
    // East of the source the water runs east (away from the source, towards lower water).
    const WaterFlow east = waterFlow(blockAt, a.x0 + 3, a.y0, a.z0);
    assert(east.x > 0.9 && std::abs(east.z) < 1.0e-6 && east.y == 0.0);
    const WaterFlow west = waterFlow(blockAt, a.x0 - 3, a.y0, a.z0);
    assert(west.x < -0.9);
    // On a diagonal it runs both ways.
    const WaterFlow diagonal = waterFlow(blockAt, a.x0 + 2, a.y0, a.z0 + 2);
    assert(diagonal.x > 0.3 && diagonal.z > 0.3);
    // A lone source on the floor, with stone round it, stands still.
    Arena b;
    for (int d = 0; d < 4; ++d) {
        const int dx = (d == 0) - (d == 1);
        const int dz = (d == 2) - (d == 3);
        b.put(dx, 0, dz, Blocks::Stone);
    }
    b.put(0, 0, 0, Blocks::Water);
    settle(b.fluids, b.world);
    const auto blockB = [&](int x, int y, int z) { return b.world.getBlock(x, y, z); };
    const WaterFlow still = waterFlow(blockB, b.x0, b.y0, b.z0);
    assert(still.x == 0.0 && still.y == 0.0 && still.z == 0.0);
    // Falling water against a wall is pulled down.
    Arena c;
    c.put(1, 3, 0, Blocks::Stone);
    c.put(0, 5, 0, Blocks::Water);
    settle(c.fluids, c.world);
    const auto blockC = [&](int x, int y, int z) { return c.world.getBlock(x, y, z); };
    assert(waterFlow(blockC, c.x0, c.y0 + 3, c.z0).y < 0.0);
}

// How high the water stands, for the body and for the mesh.
void testHeights()
{
    ChunkManager world{ 1 };
    const StarterWorldStats stats = world.initializeStarterWorld();
    const Int3 p{ stats.spawnX, stats.spawnGroundY + 30, stats.spawnZ };
    assert(world.setBlock(p.x, p.y, p.z, Blocks::Water));
    assert(world.setBlock(p.x + 1, p.y, p.z, flowingWater(4)));
    assert(world.setBlock(p.x + 2, p.y, p.z, Blocks::FallingWater));
    assert(world.setBlock(p.x + 2, p.y + 1, p.z, Blocks::FallingWater));
    const auto blockAt = [&](int x, int y, int z) { return world.getBlock(x, y, z); };
    // A source stands 8/9 of a block high, flowing water 1/9 per level less, water with water above is full.
    assert(std::abs(waterHeight(blockAt, p.x, p.y, p.z) - 8.0 / 9.0) < 1.0e-9);
    assert(std::abs(waterHeight(blockAt, p.x + 1, p.y, p.z) - 4.0 / 9.0) < 1.0e-9);
    assert(waterHeight(blockAt, p.x + 2, p.y, p.z) == 1.0);
    assert(waterHeight(blockAt, p.x + 5, p.y, p.z) == 0.0);
    // The same heights in sixteenths for the mesh: always lower for less water.
    assert(waterOwnHeight(8) == 14 && waterOwnHeight(0) == 0);
    for (int amount = 1; amount <= 8; ++amount)
        assert(waterOwnHeight(amount) > waterOwnHeight(amount - 1));
    assert(waterCellHeight(blockAt, p.x + 2, p.y, p.z) == kFullWaterHeight);
    assert(waterCellHeight(blockAt, p.x + 5, p.y, p.z) == 0);
    assert(waterCellHeight(blockAt, p.x, p.y - 1, p.z) == 0 || waterCellHeight(blockAt, p.x, p.y - 1, p.z) == -1);
}

}  // namespace

int main()
{
    testIdsAndHelpers();
    testSourceSpreadsSevenBlocks();
    testWaterDriesUp();
    testLakeFillsADugHole();
    testBreakingTheShoreDoesNotDrainALargeLake();
    testInfiniteSource();
    testWaterFallsAndSpreadsOnLanding();
    testWaterSeeksTheNearestDrop();
    testBlockInTheWay();
    testUnloadedColumnsAreWalls();
    testWaterWaitsForUnloadedNeighbours();
    testChangesAreReportedAndSaved();
    testWorkPerMoveIsBounded();
    testFlowVectors();
    testHeights();
    std::cout << "Fluid simulation smoke passed\n";
    return 0;
}
