#include "StarterWorld.hpp"

#include "DungeonBuilder.hpp"

#include <algorithm>

namespace Engine::Voxel {
namespace {

constexpr int kStarterRadius = 2;     // Columns generated around the origin.
constexpr int kCanopyRadius = 2;      // Horizontal reach of a tree's leaves.
constexpr int kSpawnClearRadius = 4;  // Area around the spawn without trees.
constexpr int kSpawnPadRadius = 2;    // Area around the spawn that is levelled.

bool isWood(BlockId id)
{
    return id == Blocks::Wood || id == Blocks::BirchWood || id == Blocks::PineWood;
}

bool isTreeBlock(BlockId id)
{
    return isWood(id) || id == Blocks::Leaves || id == Blocks::PineLeaves || id == Blocks::AutumnLeaves;
}

// Height of the highest block at or below `startY` that is neither air nor part
// of a tree, or WorldMinY - 1 if there is none.
int groundHeight(const VoxelWorld& world, int x, int z, int startY = WorldMaxY)
{
    for (int y = startY; y >= WorldMinY; --y) {
        const BlockId id = world.getBlock(x, y, z);
        if (id != Air && id != Blocks::Water && !isTreeBlock(id))
            return y;
    }
    return WorldMinY - 1;
}

struct Box {
    Int3 min;
    Int3 max;  // Inclusive.
};

template <typename Visitor>
void forEachBlock(const Box& box, Visitor&& visit)
{
    for (int z = box.min.z; z <= box.max.z; ++z)
        for (int x = box.min.x; x <= box.max.x; ++x)
            for (int y = box.min.y; y <= box.max.y; ++y)
                visit(x, y, z);
}

void clearTreeBlocks(VoxelWorld& world, const Box& box)
{
    forEachBlock(box, [&](int x, int y, int z) {
        if (isTreeBlock(world.getBlock(x, y, z)))
            world.setBlock(x, y, z, Air);
    });
}

bool containsTreeBlock(const VoxelWorld& world, const Box& box)
{
    bool found = false;
    forEachBlock(box, [&](int x, int y, int z) { found = found || isTreeBlock(world.getBlock(x, y, z)); });
    return found;
}

// Removes every tree that reaches into `volume`. Removing only the blocks inside
// it would leave half trees and floating leaves around the walls.
void removeTreesOverlapping(VoxelWorld& world, const Box& volume)
{
    for (int rootZ = volume.min.z - kCanopyRadius; rootZ <= volume.max.z + kCanopyRadius; ++rootZ) {
        for (int rootX = volume.min.x - kCanopyRadius; rootX <= volume.max.x + kCanopyRadius; ++rootX) {
            for (int rootY = WorldMinY + 1; rootY <= WorldMaxY; ++rootY) {
                const bool isTrunkBase = isWood(world.getBlock(rootX, rootY, rootZ)) && !isWood(world.getBlock(rootX, rootY - 1, rootZ));
                if (!isTrunkBase)
                    continue;

                int trunkTop = rootY;
                while (trunkTop < WorldMaxY && isWood(world.getBlock(rootX, trunkTop + 1, rootZ)))
                    ++trunkTop;

                const Box tree{ { rootX - kCanopyRadius, rootY, rootZ - kCanopyRadius },
                                { rootX + kCanopyRadius, std::min(WorldMaxY, trunkTop + 2), rootZ + kCanopyRadius } };
                const Box overlap{ { std::max(tree.min.x, volume.min.x), std::max(tree.min.y, volume.min.y),
                                     std::max(tree.min.z, volume.min.z) },
                                   { std::min(tree.max.x, volume.max.x), tree.max.y, std::min(tree.max.z, volume.max.z) } };
                if (containsTreeBlock(world, overlap))
                    clearTreeBlocks(world, tree);
            }
        }
    }
}

// Places the crypt just above the highest ground under it and fills the gap
// below so that the platform is solid where the terrain dips.
void placeCrypt(VoxelWorld& world, StarterWorldStats& stats)
{
    const DungeonBlueprint crypt = makeCryptBlueprint();
    const int x0 = kCryptOrigin.x;
    const int z0 = kCryptOrigin.z;
    const int x1 = x0 + crypt.width() - 1;
    const int z1 = z0 + crypt.depth() - 1;

    int highestGround = WorldMinY;
    for (int z = z0; z <= z1; ++z)
        for (int x = x0; x <= x1; ++x)
            highestGround = std::max(highestGround, groundHeight(world, x, z));
    stats.cryptFloorY = highestGround + 1;
    removeTreesOverlapping(world, { { x0, stats.cryptFloorY, z0 }, { x1, WorldMaxY, z1 } });

    for (int z = z0; z <= z1; ++z) {
        for (int x = x0; x <= x1; ++x) {
            for (int y = groundHeight(world, x, z, stats.cryptFloorY - 1) + 1; y < stats.cryptFloorY; ++y)
                world.setBlock(x, y, z, Blocks::Stone);
            // Carve out the rooms.
            for (int y = stats.cryptFloorY; y <= stats.cryptFloorY + crypt.wallHeight + 1; ++y)
                world.setBlock(x, y, z, Air);
        }
    }

    stats.cryptBlocksPlaced = buildDungeon(world, crypt, { x0, stats.cryptFloorY, z0 });
}

// Levels a small pad under the player. The collision box is wider than the
// block it stands on, so a higher neighbouring column would trap the player.
void prepareSpawn(VoxelWorld& world, StarterWorldStats& stats)
{
    const int sx = stats.spawnX;
    const int sz = stats.spawnZ;
    clearTreeBlocks(world, { { sx - kSpawnClearRadius, WorldMinY + 1, sz - kSpawnClearRadius },
                             { sx + kSpawnClearRadius, WorldMaxY, sz + kSpawnClearRadius } });

    stats.spawnGroundY = WorldMinY;
    for (int z = sz - kSpawnPadRadius; z <= sz + kSpawnPadRadius; ++z)
        for (int x = sx - kSpawnPadRadius; x <= sx + kSpawnPadRadius; ++x)
            stats.spawnGroundY = std::max(stats.spawnGroundY, groundHeight(world, x, z));

    for (int z = sz - kSpawnPadRadius; z <= sz + kSpawnPadRadius; ++z) {
        for (int x = sx - kSpawnPadRadius; x <= sx + kSpawnPadRadius; ++x) {
            for (int y = groundHeight(world, x, z) + 1; y < stats.spawnGroundY; ++y)
                world.setBlock(x, y, z, Blocks::Dirt);
            world.setBlock(x, stats.spawnGroundY, z, Blocks::Grass);
        }
    }
}

}  // namespace

StarterWorldStats buildStarterWorld(VoxelWorld& world, const OverworldConfig& config)
{
    StarterWorldStats stats{};
    for (int z = -kStarterRadius; z <= kStarterRadius; ++z)
        for (int x = -kStarterRadius; x <= kStarterRadius; ++x)
            stats.overworld += generateColumn(world, config, x, z);

    placeCrypt(world, stats);
    prepareSpawn(world, stats);

    stats.chunks = world.chunkCount();
    stats.blocks = world.blockCount();
    return stats;
}

}  // namespace Engine::Voxel
