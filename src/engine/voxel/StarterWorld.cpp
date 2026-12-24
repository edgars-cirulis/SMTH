#include "StarterWorld.hpp"

#include "DungeonBuilder.hpp"
#include "Village.hpp"
#include "Waystones.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace Engine::Voxel {
namespace {
constexpr int kStarterRadius = 2;
constexpr int kSpawnClearRadius = 4;
constexpr int kSpawnPadRadius = 2;
constexpr int kCryptDistance = 14;
constexpr int kCryptVillageMargin = 12;
constexpr int kCryptSearchStep = 4;

bool isTreeBlock(BlockId id)
{
    return id == Blocks::Wood || id == Blocks::BirchWood || id == Blocks::PineWood || id == Blocks::CherryLog || id == Blocks::DarkOakLog ||
           id == Blocks::Leaves || id == Blocks::PineLeaves || id == Blocks::AutumnLeaves || id == Blocks::CherryLeaves ||
           id == Blocks::DarkOakLeaves || id == Blocks::Cactus;
}

int groundHeight(const VoxelWorld& world, int x, int z, int startY = WorldMaxY)
{
    for (int y = startY; y >= WorldMinY; --y) {
        const BlockId id = world.getBlock(x, y, z);
        if (id != Air && !isWater(id) && !isPlant(id) && id != Blocks::Lava && !isTreeBlock(id))
            return y;
    }
    return WorldMinY - 1;
}

double cryptScore(const TerrainModel& terrain, int x0, int z0, int width, int depth, int spawnX, int spawnZ, int sea)
{
    int lowest = std::numeric_limits<int>::max();
    int highest = std::numeric_limits<int>::min();
    double score = 0.0;
    for (int z = 0; z < depth + kCryptSearchStep; z += kCryptSearchStep) {
        for (int x = 0; x < width + kCryptSearchStep; x += kCryptSearchStep) {
            const int top = terrain.topSolid(x0 + std::min(x, width - 1), z0 + std::min(z, depth - 1));
            lowest = std::min(lowest, top);
            highest = std::max(highest, top);
            if (top < sea + 1)
                score += 1000.0;
        }
    }
    const double dx = x0 + width * 0.5 - spawnX;
    const double dz = z0 + depth * 0.5 - spawnZ;
    return score + 10.0 * (highest - lowest) + 0.2 * std::sqrt(dx * dx + dz * dz);
}

DungeonBlueprint cryptOf(const OverworldConfig& config)
{
    return config.grandCrypt ? makeGrandCryptBlueprint() : makeCryptBlueprint();
}

void placeCrypt(VoxelWorld& world, const StarterPlan& plan, StarterWorldStats& stats)
{
    const DungeonBlueprint crypt = cryptOf(plan.config);
    const auto built = [&crypt](int x, int z) { return crypt.layout[static_cast<std::size_t>(z)][static_cast<std::size_t>(x)] != ' '; };
    const auto stepped = [&crypt](int x, int z) { return crypt.layout[static_cast<std::size_t>(z)][static_cast<std::size_t>(x)] == '/'; };
    const int x0 = plan.cryptX;
    const int z0 = plan.cryptZ;
    const int x1 = x0 + crypt.width() - 1;
    const int z1 = z0 + crypt.depth() - 1;

    int highestGround = WorldMinY;
    for (int z = z0; z <= z1; ++z)
        for (int x = x0; x <= x1; ++x)
            if (built(x - x0, z - z0))
                highestGround = std::max(highestGround, groundHeight(world, x, z));
    stats.cryptFloorY = highestGround + 1;

    for (int z = z0; z <= z1; ++z) {
        for (int x = x0; x <= x1; ++x) {
            if (!built(x - x0, z - z0))
                continue;
            const int ground = groundHeight(world, x, z, stats.cryptFloorY - 1);
            const int below = stepped(x - x0, z - z0) ? z - z1 + 5 : 0;
            if (below > 0 && ground >= stats.cryptFloorY - below)
                continue;
            for (int y = ground + 1; y < stats.cryptFloorY - below; ++y)
                world.setBlock(x, y, z, Blocks::Stone);
            for (int y = stats.cryptFloorY - below; y <= stats.cryptFloorY + crypt.wallHeight + 2; ++y)
                world.setBlock(x, y, z, Air);
        }
    }

    stats.cryptBlocksPlaced = buildDungeon(world, crypt, { x0, stats.cryptFloorY, z0 });
    stats.throne = dungeonThrone(crypt, { x0, stats.cryptFloorY, z0 });
    stats.cryptWidth = crypt.width();
    stats.cryptDepth = crypt.depth();
}

void prepareSpawn(VoxelWorld& world, StarterWorldStats& stats)
{
    const int sx = stats.spawnX;
    const int sz = stats.spawnZ;

    stats.spawnGroundY = WorldMinY;
    for (int z = sz - kSpawnPadRadius; z <= sz + kSpawnPadRadius; ++z)
        for (int x = sx - kSpawnPadRadius; x <= sx + kSpawnPadRadius; ++x)
            stats.spawnGroundY = std::max(stats.spawnGroundY, groundHeight(world, x, z));

    const int centerGround = groundHeight(world, sx, sz);
    const BlockId surface = world.getBlock(sx, centerGround, sz);
    const BlockId filler = world.getBlock(sx, centerGround - 1, sz);
    for (int z = sz - kSpawnPadRadius; z <= sz + kSpawnPadRadius; ++z) {
        for (int x = sx - kSpawnPadRadius; x <= sx + kSpawnPadRadius; ++x) {
            for (int y = groundHeight(world, x, z) + 1; y < stats.spawnGroundY; ++y)
                world.setBlock(x, y, z, filler);
            world.setBlock(x, stats.spawnGroundY, z, surface);
            for (int y = stats.spawnGroundY + 1; y <= stats.spawnGroundY + 4; ++y)
                world.setBlock(x, y, z, Air);
        }
    }
}
}

StarterPlan planStarterWorld(const OverworldConfig& base)
{
    StarterPlan plan;
    plan.config = base;
    plan.config.treeClearings.clear();
    const SpawnSite site = findSpawnSite(plan.config);
    plan.spawnX = site.x;
    plan.spawnZ = site.z;

    const TerrainModel& terrain = terrainModel(plan.config);
    const DungeonBlueprint crypt = cryptOf(plan.config);
    const int spawnColumnX = floorDiv(site.x, ChunkSize);
    const int spawnColumnZ = floorDiv(site.z, ChunkSize);
    const int minX = (spawnColumnX - kStarterRadius) * ChunkSize + 2;
    const int minZ = (spawnColumnZ - kStarterRadius) * ChunkSize + 2;
    const int maxX = (spawnColumnX + kStarterRadius + 1) * ChunkSize - 3 - crypt.width() + 1;
    const int maxZ = (spawnColumnZ + kStarterRadius + 1) * ChunkSize - 3 - crypt.depth() + 1;

    double best = std::numeric_limits<double>::max();
    plan.cryptX = minX;
    plan.cryptZ = minZ;
    for (int z = minZ; z <= maxZ; z += kCryptSearchStep) {
        for (int x = minX; x <= maxX; x += kCryptSearchStep) {
            const bool nearSpawn = site.x >= x - kCryptDistance && site.x <= x + crypt.width() - 1 + kCryptDistance &&
                                   site.z >= z - kCryptDistance && site.z <= z + crypt.depth() - 1 + kCryptDistance;
            if (nearSpawn)
                continue;
            if (plan.config.generateVillages && insideVillage(terrain, x + crypt.width() / 2, z + crypt.depth() / 2,
                                                              std::max(crypt.width(), crypt.depth()) / 2 + kCryptVillageMargin))
                continue;
            const double score = cryptScore(terrain, x, z, crypt.width(), crypt.depth(), site.x, site.z, plan.config.seaLevel);
            if (score < best) {
                best = score;
                plan.cryptX = x;
                plan.cryptZ = z;
            }
        }
    }

    plan.config.treeClearings.push_back({ plan.cryptX - 1, plan.cryptZ - 1, plan.cryptX + crypt.width(), plan.cryptZ + crypt.depth() });
    plan.config.treeClearings.push_back(
        { site.x - kSpawnClearRadius, site.z - kSpawnClearRadius, site.x + kSpawnClearRadius, site.z + kSpawnClearRadius });
    plan.config.firstWaystone.reset();
    if (plan.config.waystones)
        if (const std::optional<WaystoneSite> stone = waystoneNear(plan.config, terrain, site.x, site.z))
            plan.config.firstWaystone = SitePoint{ stone->x, stone->z, stone->groundY };
    return plan;
}

StarterWorldStats buildStarterWorld(VoxelWorld& world, const StarterPlan& plan)
{
    StarterWorldStats stats{};
    stats.config = plan.config;
    stats.spawnX = plan.spawnX;
    stats.spawnZ = plan.spawnZ;
    stats.cryptX = plan.cryptX;
    stats.cryptZ = plan.cryptZ;

    const int spawnColumnX = floorDiv(plan.spawnX, ChunkSize);
    const int spawnColumnZ = floorDiv(plan.spawnZ, ChunkSize);
    for (int z = -kStarterRadius; z <= kStarterRadius; ++z)
        for (int x = -kStarterRadius; x <= kStarterRadius; ++x)
            stats.overworld += generateColumn(world, plan.config, spawnColumnX + x, spawnColumnZ + z);

    placeCrypt(world, plan, stats);
    prepareSpawn(world, stats);

    stats.chunks = world.chunkCount();
    stats.blocks = world.blockCount();
    return stats;
}

StarterWorldStats buildStarterWorld(VoxelWorld& world, const OverworldConfig& config)
{
    return buildStarterWorld(world, planStarterWorld(config));
}
}
