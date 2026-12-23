#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/voxel/Blocks.hpp"
#include "engine/voxel/ChunkManager.hpp"
#include "engine/voxel/FluidSimulation.hpp"
#include "engine/voxel/Fluids.hpp"
#include "engine/voxel/GravityBlocks.hpp"
#include "engine/voxel/LegacyWorldImport.hpp"
#include "engine/voxel/WorldSave.hpp"
#include "engine/voxel/WorldStorage.hpp"

#include "TempWorld.hpp"

#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <iostream>
#include <random>
#include <thread>
#include <vector>

using namespace Engine::Voxel;
using Engine::Voxel::Testing::TempFolder;

namespace {
struct Sim {
    FluidSimulation fluids;
    GravityBlocks gravity;
};

void tick(ChunkManager& world, Sim& sim)
{
    for (const Int3 changed : world.takeChanges()) {
        sim.gravity.notify(changed);
        sim.fluids.notify(changed);
    }
    sim.gravity.step(world);
    sim.fluids.step(world);
}

void stream(ChunkManager& world, Int3 center, int radius)
{
    int quiet = 0;
    for (int i = 0; i < 40000 && quiet < 3; ++i) {
        const ChunkStreamingStats stats = world.updateStreaming(center, radius, 4);
        const bool calm =
            stats.pendingColumns == 0 && stats.generatedColumns == 0 && stats.restoredChunks == 0 && world.pendingLightColumns() == 0;
        quiet = calm ? quiet + 1 : 0;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    assert(quiet >= 3);
}

void run(ChunkManager& world, Sim& sim, Int3 center, int radius, int ticks)
{
    for (int i = 0; i < ticks; ++i) {
        tick(world, sim);
        if (i % 20 == 0)
            world.updateStreaming(center, radius, 2);
    }
}

void settle(ChunkManager& world, Sim& sim, Int3 center, int radius)
{
    for (int round = 0; round < 30; ++round) {
        stream(world, center, radius);
        bool quiet = false;
        for (int i = 0; i < 4000 && !quiet; ++i) {
            tick(world, sim);
            quiet = sim.fluids.idle() && sim.gravity.idle() && world.takeChanges().empty();
        }
        if (quiet && world.pendingLightColumns() == 0)
            return;
    }
}

struct Snapshot {
    int centerX = 0;
    int centerZ = 0;
    int radius = 0;
    std::vector<BlockId> blocks;
    std::vector<std::uint8_t> light;
};

std::uint8_t knownLight(std::uint8_t light)
{
    return light == kUnknownLight ? packLight(MaxLight, 0) : light;
}

Snapshot capture(const ChunkManager& world, int centerX, int centerZ, int radius)
{
    Snapshot out;
    out.centerX = centerX;
    out.centerZ = centerZ;
    out.radius = radius;
    for (int z = centerZ - radius; z <= centerZ + radius; ++z) {
        for (int x = centerX - radius; x <= centerX + radius; ++x) {
            for (int y = WorldMinY; y <= WorldMaxY; ++y) {
                out.blocks.push_back(world.getBlockOr(x, y, z, 65535));
                out.light.push_back(knownLight(world.getLight(x, y, z)));
            }
        }
    }
    return out;
}

struct Differences {
    std::size_t blocks = 0;
    std::size_t light = 0;
};

Differences compare(const Snapshot& a, const Snapshot& b)
{
    assert(a.blocks.size() == b.blocks.size());
    Differences result;
    const std::size_t height = static_cast<std::size_t>(WorldMaxY - WorldMinY + 1);
    const std::size_t width = static_cast<std::size_t>(2 * a.radius + 1);
    for (std::size_t i = 0; i < a.blocks.size(); ++i) {
        const bool blockDiffers = a.blocks[i] != b.blocks[i];
        const bool lightDiffers = !blockDiffers && a.light[i] != b.light[i];
        result.blocks += blockDiffers;
        result.light += lightDiffers;
        if ((blockDiffers || lightDiffers) && result.blocks + result.light <= 6) {
            const int y = WorldMinY + static_cast<int>(i % height);
            const int x = a.centerX - a.radius + static_cast<int>(i / height % width);
            const int z = a.centerZ - a.radius + static_cast<int>(i / height / width);
            std::fprintf(stderr, "  difference at %d %d %d: block %d -> %d, light %02x -> %02x\n", x, y, z, a.blocks[i], b.blocks[i],
                         a.light[i], b.light[i]);
        }
    }
    return result;
}

int topSolid(const ChunkManager& world, int x, int z)
{
    for (int y = WorldMaxY; y > WorldMinY; --y)
        if (blockDefinition(world.getBlock(x, y, z)).solid)
            return y;
    return WorldMinY;
}

struct Site {
    int spawnX = 0;
    int spawnZ = 0;
    Int3 home{};
};

void buildScene(ChunkManager& world, Sim& sim, const Site& site)
{
    std::mt19937 random(5);
    const int bx = site.spawnX + 3;
    const int bz = site.spawnZ + 3;
    const int gy = topSolid(world, bx, bz);
    for (int y = gy + 1; y <= gy + 14; ++y) {
        for (int dx = 0; dx < 6; ++dx) {
            for (int dz = 0; dz < 6; ++dz) {
                const bool wall = dx == 0 || dz == 0 || dx == 5 || dz == 5;
                BlockId id = wall ? ((y % 3 == 0) ? Blocks::Stone : Blocks::Wood) : Air;
                if (y == gy + 7 && !wall)
                    id = Blocks::Wood;
                world.setBlock(bx + dx, y, bz + dz, id, ChunkManager::LightUpdate::Later);
            }
        }
    }
    world.updateLight();
    world.setBlock(bx + 2, gy + 6, bz + 2, Blocks::Glowstone);
    world.setBlock(bx + 2, gy + 8, bz + 2, Blocks::Water);
    world.setBlock(bx + 3, gy + 8, bz + 3, Blocks::Water);
    world.setBlock(bx, gy + 8, bz + 2, Air);

    const int px = site.spawnX - 8;
    const int pz = site.spawnZ + 2;
    const int pg = topSolid(world, px, pz);
    for (int dy = 0; dy < 4; ++dy)
        for (int dx = 0; dx < 5; ++dx)
            for (int dz = 0; dz < 5; ++dz)
                world.setBlock(px + dx, pg - dy, pz + dz, Air, ChunkManager::LightUpdate::Later);
    world.updateLight();
    world.setBlock(px - 1, pg + 1, pz + 2, Blocks::Water);

    for (int i = 0; i < 6; ++i)
        world.setBlock(site.spawnX + 12, topSolid(world, site.spawnX + 12, site.spawnZ) + 6 + i, site.spawnZ, Blocks::Sand);
    for (int i = 0; i < 10; ++i) {
        const int x = site.spawnX - 4 + i;
        const int z = site.spawnZ - 6;
        world.setBlock(x, topSolid(world, x, z) + 1, z, Blocks::Allium);
    }
    run(world, sim, site.home, 3, 600);

    const Int3 away{ site.home.x + 9, 0, site.home.z + 2 };
    stream(world, away, 3);
    run(world, sim, away, 3, 200);
    stream(world, site.home, 3);
    run(world, sim, site.home, 3, 400);
    for (int i = 0; i < 30; ++i) {
        const int x = bx + static_cast<int>(random() % 10) - 2;
        const int z = bz + static_cast<int>(random() % 10) - 2;
        world.setBlock(x, gy + 1 + static_cast<int>(random() % 12), z, (random() % 2) ? Blocks::Water : Blocks::Glowstone);
    }
    settle(world, sim, site.home, 3);
}

Site startSession(ChunkManager& world, WorldStorage& storage)
{
    world.setStorage(&storage);
    const StarterWorldStats stats = world.initializeStarterWorld();
    Site site;
    site.spawnX = stats.spawnX;
    site.spawnZ = stats.spawnZ;
    site.home = { floorDiv(stats.spawnX, ChunkSize), 0, floorDiv(stats.spawnZ, ChunkSize) };
    return site;
}

void testRejoinKeepsTheWorld()
{
    TempFolder folder("csos_reload_world");
    Snapshot before;
    Site site;
    {
        WorldStorage storage(folder.path());
        ChunkManager world(2);
        site = startSession(world, storage);
        world.loadAround(site.home, 3);
        Sim sim;
        buildScene(world, sim, site);
        before = capture(world, site.spawnX, site.spawnZ, 24);
        assert(world.unsavedColumns() > 0);
        assert(world.saveModifiedColumns() == 0);
        assert(storage.flush());
    }

    WorldStorage storage(folder.path());
    ChunkManager world(2);
    startSession(world, storage);
    world.loadAround(site.home, 2);
    Sim sim;
    settle(world, sim, site.home, 3);
    const Differences differences = compare(before, capture(world, site.spawnX, site.spawnZ, 24));
    std::printf("rejoin: %zu block differences, %zu light differences\n", differences.blocks, differences.light);
    assert(differences.blocks == 0);
    assert(differences.light == 0);
    assert(world.unsavedColumns() == 0);
    assert(storage.damagedColumns() == 0);
}

void testSavingWhileWaterFlows()
{
    TempFolder folder("csos_reload_flowing");
    Site site;
    int wx = 0;
    int wy = 0;
    int wz = 0;
    Snapshot atSave;
    Snapshot settled;
    {
        WorldStorage storage(folder.path());
        ChunkManager world(2);
        site = startSession(world, storage);
        world.loadAround(site.home, 3);
        Sim sim;

        bool found = false;
        for (int radius = 1; radius < 80 && !found; ++radius) {
            for (int dz = -radius; dz <= radius && !found; ++dz) {
                for (int dx = -radius; dx <= radius && !found; ++dx) {
                    if (std::max(std::abs(dx), std::abs(dz)) != radius)
                        continue;
                    const int x = site.spawnX + dx;
                    const int z = site.spawnZ + dz;
                    for (int y = 140; y > 40 && !found; --y) {
                        if (world.getBlock(x, y, z) == Blocks::Water && blockDefinition(world.getBlock(x + 1, y, z)).solid &&
                            world.getBlock(x, y + 1, z) == Air) {
                            wx = x;
                            wy = y;
                            wz = z;
                            found = true;
                        }
                        if (blockDefinition(world.getBlock(x, y, z)).solid)
                            break;
                    }
                }
            }
        }
        assert(found);
        for (int dy = -2; dy <= 2; ++dy)
            for (int dx = 1; dx <= 5; ++dx)
                for (int dz = -2; dz <= 2; ++dz)
                    world.setBlock(wx + dx, wy + dy, wz + dz, Air, ChunkManager::LightUpdate::Later);
        world.updateLight();
        run(world, sim, site.home, 3, 120);
        assert(!sim.fluids.idle() || sim.fluids.deferred() > 0);

        atSave = capture(world, wx, wz, 24);
        assert(world.saveModifiedColumns() == 0);
        assert(storage.flush());
        settle(world, sim, site.home, 3);
        settled = capture(world, wx, wz, 24);
    }

    WorldStorage storage(folder.path());
    ChunkManager world(2);
    startSession(world, storage);
    world.loadAround(site.home, 2);
    stream(world, site.home, 3);
    const Differences atLoad = compare(atSave, capture(world, wx, wz, 24));
    std::printf("mid-flow rejoin: %zu block differences at load\n", atLoad.blocks);
    assert(atLoad.blocks == 0);

    Sim sim;
    settle(world, sim, site.home, 3);
    const Differences later = compare(settled, capture(world, wx, wz, 24));
    std::printf("mid-flow rejoin after settling: %zu block differences\n", later.blocks);
    assert(later.blocks == 0);
}

void testWalkingAwayAndBack()
{
    TempFolder folder("csos_reload_walk");
    WorldStorage storage(folder.path());
    ChunkManager world(2);
    const Site site = startSession(world, storage);
    world.loadAround(site.home, 3);
    Sim sim;
    buildScene(world, sim, site);
    const Snapshot before = capture(world, site.spawnX, site.spawnZ, 24);
    const std::size_t dirty = world.unsavedColumns();
    assert(dirty > 0);

    for (int step = 1; step <= 6; ++step)
        stream(world, { site.home.x + step * 6, 0, site.home.z }, 3);
    assert(world.unsavedColumns() == 0);
    assert(storage.flush());
    assert(storage.readColumn(site.home.x, site.home.z));

    for (int step = 5; step >= 0; --step)
        stream(world, { site.home.x + step * 6, 0, site.home.z }, 3);
    settle(world, sim, site.home, 3);
    const Differences differences = compare(before, capture(world, site.spawnX, site.spawnZ, 24));
    std::printf("walk away and back: %zu block differences, %zu light differences\n", differences.blocks, differences.light);
    assert(differences.blocks == 0);
    assert(differences.light == 0);
}

void testLegacyWorldImport()
{
    TempFolder folder("csos_reload_import");
    const std::filesystem::path legacyFile = folder.path() / "world.sav";
    std::filesystem::create_directories(folder.path());

    const int farX = 14 * ChunkSize + 5;
    const int farZ = 9 * ChunkSize + 3;
    const Int3 farColumn{ floorDiv(farX, ChunkSize), 0, floorDiv(farZ, ChunkSize) };
    Site site;
    Snapshot nearSpawn;
    Snapshot farAway;
    std::size_t editedColumns = 0;
    {
        ChunkManager world(2);
        const StarterWorldStats stats = world.initializeStarterWorld();
        site.spawnX = stats.spawnX;
        site.spawnZ = stats.spawnZ;
        site.home = { floorDiv(stats.spawnX, ChunkSize), 0, floorDiv(stats.spawnZ, ChunkSize) };
        world.loadAround(site.home, 2);

        WorldEdits legacy;
        const auto edit = [&](int x, int y, int z, BlockId id) {
            const BlockId plantAbove = world.getBlock(x, y + 1, z);
            assert(world.setBlock(x, y, z, id));
            legacy.set({ x, y, z }, id);
            if (isPlant(plantAbove) && world.getBlock(x, y + 1, z) == Air)
                legacy.set({ x, y + 1, z }, Air);
        };
        const int gx = site.spawnX + 5;
        const int gz = site.spawnZ + 1;
        const int top = topSolid(world, gx, gz);
        edit(gx, top, gz, Air);
        edit(gx, top + 3, gz, Blocks::Brick);
        edit(gx + 1, top + 9, gz, Blocks::Glowstone);
        edit(gx + 2, top + 1, gz, Blocks::Water);
        edit(gx + 3, top + 12, gz, Blocks::Sand);
        nearSpawn = capture(world, site.spawnX, site.spawnZ, 20);

        world.loadAround(farColumn, 2);
        const int farTop = topSolid(world, farX, farZ);
        edit(farX, farTop, farZ, Air);
        edit(farX + 1, farTop + 2, farZ, Blocks::Stone);
        edit(farX + 2, farTop + 40, farZ, Blocks::Glowstone);
        edit(farX - 15, farTop + 1, farZ + 18, Blocks::Stone);
        farAway = capture(world, farX, farZ, 20);

        saveWorld(legacyFile, kDefaultWorldSeed, legacy);
        editedColumns = legacy.columns().size();
    }

    const std::optional<WorldSave> loaded = loadWorldSave(legacyFile, kDefaultWorldSeed);
    assert(loaded && loaded->edits.columns().size() == editedColumns && editedColumns >= 3);
    WorldStorage storage(folder.path() / "world");
    assert(importLegacyWorld(loaded->edits, kDefaultWorldSeed, storage) == editedColumns);

    ChunkManager world(2);
    world.setStorage(&storage);
    world.initializeStarterWorld();
    world.loadAround(site.home, 2);
    const Differences spawnDifferences = compare(nearSpawn, capture(world, site.spawnX, site.spawnZ, 20));
    world.loadAround(farColumn, 2);
    const Differences farDifferences = compare(farAway, capture(world, farX, farZ, 20));
    std::printf("import: %zu columns, block differences near spawn %zu / far %zu\n", editedColumns, spawnDifferences.blocks,
                farDifferences.blocks);
    assert(spawnDifferences.blocks == 0);
    assert(farDifferences.blocks == 0);
    assert(storage.damagedColumns() == 0);
}
}

int main()
{
    testRejoinKeepsTheWorld();
    testSavingWhileWaterFlows();
    testWalkingAwayAndBack();
    testLegacyWorldImport();
    std::cout << "World reload smoke passed\n";
    return 0;
}
