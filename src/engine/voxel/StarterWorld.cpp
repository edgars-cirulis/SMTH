#include "StarterWorld.hpp"

#include <algorithm>

namespace Engine::Voxel {
namespace {
bool isTreeBlock(BlockId id)
{
    return id == BlockRegistry::Wood || id == BlockRegistry::Leaves || id == BlockRegistry::PineLeaves || id == BlockRegistry::AutumnLeaves;
}

// A tree can overhang the handcrafted crypt while its trunk is inside the
// construction footprint. Clearing only the footprint leaves detached foliage
// outside the walls. Remove the complete tree whenever any of its voxels would
// intersect the crypt's playable volume.
void removeTreesOverlappingCrypt(VoxelWorld& world, int cryptX, int cryptZ, int width, int depth, int floorY)
{
    constexpr int kCanopyRadius = 2;
    constexpr int kWorldMaxY = ChunkSize * 2 - 1;
    const int wood = BlockRegistry::Wood;

    for (int rootZ = cryptZ - kCanopyRadius; rootZ < cryptZ + depth + kCanopyRadius; ++rootZ) {
        for (int rootX = cryptX - kCanopyRadius; rootX < cryptX + width + kCanopyRadius; ++rootX) {
            for (int rootY = 1; rootY <= kWorldMaxY; ++rootY) {
                if (world.getBlock(rootX, rootY, rootZ) != wood || world.getBlock(rootX, rootY - 1, rootZ) == wood)
                    continue;

                int trunkTop = rootY;
                while (trunkTop < kWorldMaxY && world.getBlock(rootX, trunkTop + 1, rootZ) == wood)
                    ++trunkTop;

                bool overlapsCrypt = false;
                const int treeTop = std::min(kWorldMaxY, trunkTop + 2);
                for (int z = rootZ - kCanopyRadius; z <= rootZ + kCanopyRadius && !overlapsCrypt; ++z) {
                    for (int x = rootX - kCanopyRadius; x <= rootX + kCanopyRadius && !overlapsCrypt; ++x) {
                        if (x < cryptX || x >= cryptX + width || z < cryptZ || z >= cryptZ + depth)
                            continue;
                        for (int y = std::max(floorY, rootY); y <= treeTop; ++y) {
                            if (isTreeBlock(world.getBlock(x, y, z))) {
                                overlapsCrypt = true;
                                break;
                            }
                        }
                    }
                }

                if (!overlapsCrypt)
                    continue;

                for (int z = rootZ - kCanopyRadius; z <= rootZ + kCanopyRadius; ++z) {
                    for (int x = rootX - kCanopyRadius; x <= rootX + kCanopyRadius; ++x) {
                        for (int y = rootY; y <= treeTop; ++y) {
                            if (isTreeBlock(world.getBlock(x, y, z)))
                                world.setBlock(x, y, z, Air);
                        }
                    }
                }
            }
        }
    }
}
}  // namespace

StarterWorldStats StarterWorldBuilder::build(VoxelWorld& world, const BlockRegistry& blocks, std::uint32_t seed)
{
    StarterWorldStats stats{};
    OverworldConfig config{};
    config.seed = seed;
    config.minChunkX = -2;
    config.maxChunkX = 2;
    config.minChunkZ = -2;
    config.maxChunkZ = 2;
    config.baseHeight = 8;
    config.heightVariation = 6;
    config.generateTrees = true;
    stats.overworld = WorldGenerator::generateOverworld(world, blocks, config);

    const DungeonBlueprint crypt = DungeonBuilder::makeCryptBlueprint();
    constexpr int cryptX = 24;
    constexpr int cryptZ = 24;
    int highestGround = 0;
    for (int z = 0; z < static_cast<int>(crypt.layout.size()); ++z) {
        for (int x = 0; x < static_cast<int>(crypt.layout[static_cast<std::size_t>(z)].size()); ++x) {
            for (int y = ChunkSize * 2 - 1; y >= 0; --y) {
                const BlockId id = world.getBlock(cryptX + x, y, cryptZ + z);
                if (id != Air && !isTreeBlock(id)) {
                    highestGround = std::max(highestGround, y);
                    break;
                }
            }
        }
    }

    stats.cryptFloorY = highestGround + 1;
    const int cryptWidth = static_cast<int>(crypt.layout.front().size());
    const int cryptDepth = static_cast<int>(crypt.layout.size());
    removeTreesOverlappingCrypt(world, cryptX, cryptZ, cryptWidth, cryptDepth, stats.cryptFloorY);
    for (int z = 0; z < cryptDepth; ++z) {
        for (int x = 0; x < cryptWidth; ++x) {
            int ground = -1;
            for (int y = stats.cryptFloorY - 1; y >= 0; --y) {
                const BlockId id = world.getBlock(cryptX + x, y, cryptZ + z);
                if (id != Air && !isTreeBlock(id)) {
                    ground = y;
                    break;
                }
            }

            // Fill support columns so the raised crypt platform is solid even
            // where the procedural terrain dips below its highest neighbour.
            for (int y = ground + 1; y < stats.cryptFloorY; ++y)
                world.setBlock(cryptX + x, y, cryptZ + z, blocks.find("stone"));

            // Clear tree crowns and terrain from the crypt's playable volume.
            for (int y = stats.cryptFloorY; y <= stats.cryptFloorY + crypt.wallHeight + 1; ++y)
                world.setBlock(cryptX + x, y, cryptZ + z, Air);
        }
    }

    stats.crypt = DungeonBuilder::build(world, crypt, { cryptX, stats.cryptFloorY, cryptZ });
    stats.chunks = world.chunkCount();
    stats.blocks = world.blockCount();
    return stats;
}

}  // namespace Engine::Voxel
