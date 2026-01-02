#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/voxel/Biomes.hpp"
#include "engine/voxel/Blocks.hpp"
#include "engine/voxel/WorldGenerator.hpp"

#include <cassert>
#include <iostream>
#include <map>
#include <set>

using namespace Engine::Voxel;

namespace {
constexpr int kRadius = 12;

bool isRockStone(BlockId id) noexcept
{
    switch (id) {
        case Blocks::Stone:
        case Blocks::Cobblestone:
        case Blocks::Andesite:
        case Blocks::Granite:
        case Blocks::Moss:
        case Blocks::Sandstone:
        case Blocks::Terracotta:
        case Blocks::TerracottaOrange:
        case Blocks::TerracottaBrown:
        case Blocks::Calcite:
        case Blocks::Gravel:
            return true;
        default:
            return false;
    }
}

void testRocks()
{
    OverworldConfig with;
    OverworldConfig without;
    without.generateRocks = false;
    VoxelWorld rocky;
    VoxelWorld bare;
    std::size_t counted = 0;
    for (int cz = -kRadius; cz < kRadius; ++cz) {
        for (int cx = -kRadius; cx < kRadius; ++cx) {
            counted += generateColumn(rocky, with, cx, cz).rockBlocks;
            assert(generateColumn(bare, without, cx, cz).rockBlocks == 0);
        }
    }
    assert(counted > 400);

    std::size_t rocks = 0;
    std::size_t lostPlants = 0;
    std::set<BlockId> kinds;
    constexpr int kEdge = kRadius * ChunkSize;
    for (int z = -kEdge; z < kEdge; ++z) {
        for (int x = -kEdge; x < kEdge; ++x) {
            for (int y = 40; y < 200; ++y) {
                const BlockId now = rocky.getBlock(x, y, z);
                const BlockId before = bare.getBlock(x, y, z);
                if (now == before)
                    continue;
                if (now == Air && isPlant(before)) {
                    ++lostPlants;
                    continue;
                }
                assert(isRockStone(now));
                assert(before == Air || isPlant(before));
                ++rocks;
                kinds.insert(now);
                int ground = y - 1;
                while (isRockStone(rocky.getBlock(x, ground, z)) && bare.getBlock(x, ground, z) == Air)
                    --ground;
                const BlockId under = rocky.getBlock(x, ground, z);
                assert(under != Air && !isWater(under) && !isPlant(under));
            }
        }
    }
    assert(rocks == counted);
    assert(kinds.size() >= 5);
    std::cout << "rocks: " << rocks << " blocks of " << kinds.size() << " kinds in " << (2 * kRadius) * (2 * kRadius) << " columns, "
              << lostPlants << " plants made room\n";

    VoxelWorld backwards;
    for (int cz = kRadius - 1; cz >= -kRadius; --cz)
        for (int cx = kRadius - 1; cx >= -kRadius; --cx)
            generateColumn(backwards, with, cx, cz);
    for (int z = -kEdge; z < kEdge; ++z)
        for (int x = -kEdge; x < kEdge; ++x)
            for (int y = 40; y < 200; ++y)
                assert(rocky.getBlock(x, y, z) == backwards.getBlock(x, y, z));
}

void testBanksAndScree()
{
    const OverworldConfig config;
    const TerrainModel terrain(config.seed, config.seaLevel);
    std::size_t banks = 0;
    std::size_t grassedBanks = 0;
    std::size_t scree = 0;
    std::map<BlockId, std::size_t> bankBlocks;
    constexpr int kEdge = 24 * ChunkSize;
    for (int z = -kEdge; z < kEdge; z += 2) {
        for (int x = -kEdge; x < kEdge; x += 2) {
            const ColumnInfo info = describeColumn(terrain, x, z);
            if (info.flooded)
                continue;
            const float altitude = info.shape.height - static_cast<float>(config.seaLevel);
            if (info.biome == Biome::Swamp)
                continue;
            if (altitude < 1.25f) {
                ++banks;
                if (info.topBlock == Blocks::Grass || info.topBlock == Blocks::Dirt)
                    ++grassedBanks;
                ++bankBlocks[info.topBlock];
            }
            if (info.slope > 0.9f && info.slope < 1.3f && info.topBlock == Blocks::Gravel && altitude > 2.0f)
                ++scree;
        }
    }
    assert(banks > 200);
    assert(grassedBanks == 0);
    assert(bankBlocks[Blocks::Sand] > 0);
    assert(scree > 0);
    std::cout << "banks: " << banks << " low columns, none grassed; scree: " << scree << " columns\n";
}
}

int main()
{
    testRocks();
    testBanksAndScree();
    std::cout << "landforms_smoke passed\n";
    return 0;
}
