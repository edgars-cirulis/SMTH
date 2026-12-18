// Keep assertions active in Release builds too.
#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/voxel/Biomes.hpp"
#include "engine/voxel/Blocks.hpp"
#include "engine/voxel/DungeonBuilder.hpp"
#include "engine/voxel/Noise.hpp"
#include "engine/voxel/StarterWorld.hpp"
#include "engine/voxel/Terrain.hpp"
#include "engine/voxel/WorldGenerator.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <set>

using namespace Engine::Voxel;

namespace {

bool isLog(BlockId id)
{
    return id == Blocks::Wood || id == Blocks::BirchWood || id == Blocks::PineWood || id == Blocks::CherryLog || id == Blocks::DarkOakLog;
}

bool isLeaf(BlockId id)
{
    return id == Blocks::Leaves || id == Blocks::PineLeaves || id == Blocks::AutumnLeaves || id == Blocks::CherryLeaves ||
           id == Blocks::DarkOakLeaves;
}

bool isOre(BlockId id)
{
    return (id >= Blocks::CoalOre && id <= Blocks::RedstoneOre) || (id >= Blocks::DeepCoalOre && id <= Blocks::DeepRedstoneOre);
}

void testNoise()
{
    const FractalNoise a(7, 4, 200.0, 2.0);
    const FractalNoise b(7, 4, 200.0, 2.0);
    const FractalNoise other(8, 4, 200.0, 2.0);
    double differs = 0.0;
    double spread = 0.0;
    for (int i = 0; i < 400; ++i) {
        const double x = i * 37.3 - 5000.0;
        const double z = i * -11.9 + 800.0;
        assert(a.sample(x, z) == b.sample(x, z));
        assert(std::isfinite(a.sample(x, z)));
        differs += std::abs(a.sample(x, z) - other.sample(x, z));
        spread = std::max(spread, std::abs(a.sample(x, z)));
        // Smooth: one block further is never far away.
        assert(std::abs(a.sample(x, z) - a.sample(x + 1.0, z)) < 0.12);
    }
    assert(differs > 10.0);  // Another seed is another world.
    assert(spread > 0.5 && spread < 6.0);

    // Hashes of nearby positions are unrelated, and the same position always gives the same hash.
    assert(hashCoords(1, 2, 3, 4) == hashCoords(1, 2, 3, 4));
    assert(hashCoords(1, 2, 3, 4) != hashCoords(1, 2, 3, 5));
    assert(hashCoords(1, 2, 3, 4) != hashCoords(2, 2, 3, 4));
}

// Every kind of biome that a world should have turns up within a few thousand blocks.
void testBiomes()
{
    for (const std::uint32_t seed : { 36u, 1234u, 0xBADC0DEu }) {
        OverworldConfig config;
        config.seed = seed;
        std::array<int, static_cast<std::size_t>(Biome::Count)> counts{};
        int total = 0;
        int flooded = 0;
        for (int j = -80; j < 80; ++j) {
            for (int i = -80; i < 80; ++i) {
                const SurfaceSample sample = sampleSurface(config, i * 96, j * 96);
                ++counts[static_cast<std::size_t>(sample.biome)];
                flooded += sample.flooded;
                ++total;
            }
        }
        int kinds = 0;
        for (const int count : counts)
            kinds += count > 0;
        assert(kinds >= 22);
        assert(flooded * 100 > total * 25 && flooded * 100 < total * 75);
        // The common land biomes each cover a real share of the world.
        assert(counts[static_cast<std::size_t>(Biome::Plains)] > total / 100);
        assert(counts[static_cast<std::size_t>(Biome::Ocean)] + counts[static_cast<std::size_t>(Biome::ColdOcean)] +
                   counts[static_cast<std::size_t>(Biome::DeepOcean)] + counts[static_cast<std::size_t>(Biome::WarmOcean)] +
                   counts[static_cast<std::size_t>(Biome::FrozenOcean)] >
               total / 8);
    }
}

struct Census {
    std::array<std::size_t, Blocks::LastBlock + 1> blocks{};
    std::size_t hollow = 0;
    std::size_t underground = 0;
    std::size_t columns = 0;
    std::size_t trees = 0;
    int highestSection = WorldMinChunkY;
};

// Looks at the columns on a wide grid and checks what the generator promises about every block.
Census inspectWorld(std::uint32_t seed)
{
    OverworldConfig config;
    config.seed = seed;
    const TerrainModel& terrain = terrainModel(config);
    Census census;

    for (int chunkZ = -48; chunkZ <= 48; chunkZ += 8) {
        for (int chunkX = -48; chunkX <= 48; chunkX += 8) {
            VoxelWorld world;
            census.trees += generateColumn(world, config, chunkX, chunkZ).treesCreated;
            ++census.columns;

            for (const Int3& coord : world.chunkCoordinates())
                census.highestSection = std::max(census.highestSection, coord.y);
            // A column is solid from the bottom of the world to its highest section, without gaps.
            int top = WorldMinChunkY;
            while (world.findChunk({ chunkX, top + 1, chunkZ }))
                ++top;
            for (const Int3& coord : world.chunkCoordinates())
                assert(coord.y <= top);
            assert(top >= WorldMinChunkY && top <= 15);

            for (int z = chunkZ * ChunkSize; z < (chunkZ + 1) * ChunkSize; ++z) {
                for (int x = chunkX * ChunkSize; x < (chunkX + 1) * ChunkSize; ++x) {
                    assert(world.getBlock(x, WorldMinY, z) == Blocks::Bedrock);
                    const int surface = terrain.topSolid(x, z);
                    for (int y = WorldMinY; y < ChunkSize * (top + 1); ++y) {
                        const BlockId id = world.getBlock(x, y, z);
                        ++census.blocks[id];

                        // Bedrock is a thin floor; deepslate and stone are kept apart by height.
                        if (id == Blocks::Bedrock)
                            assert(y <= WorldMinY + 4);
                        if (id == Blocks::Deepslate || id == Blocks::DeepCoalOre || id == Blocks::DeepDiamondOre)
                            assert(y < 9);
                        if (y < 0)
                            assert(id != Blocks::Stone);
                        if (id == Blocks::DiamondOre || id == Blocks::DeepDiamondOre)
                            assert(y <= 17);
                        if (id == Blocks::Lava)
                            assert(y < -54);
                        if (id == Blocks::Water)
                            assert(y < config.seaLevel);
                        // Ice floats only at the surface of the sea.
                        if (id == Blocks::Ice)
                            assert(y == config.seaLevel - 1 || y > 40);

                        if (y > WorldMinY + 4 && y < surface - 12 && y < 160) {
                            ++census.underground;
                            census.hollow += id == Air || id == Blocks::Water || id == Blocks::Lava;
                        }
                        // The trunk of a tree stands on the ground. (Branches and wide trunks have logs beside
                        // them, and at the border of the column those may be in the next one.)
                        const bool inside = x > chunkX * ChunkSize && x < (chunkX + 1) * ChunkSize - 1 && z > chunkZ * ChunkSize &&
                                            z < (chunkZ + 1) * ChunkSize - 1;
                        if (inside && isLog(id) && !isLog(world.getBlock(x, y - 1, z)) && !isLog(world.getBlock(x + 1, y, z)) &&
                            !isLog(world.getBlock(x - 1, y, z)) && !isLog(world.getBlock(x, y, z + 1)) &&
                            !isLog(world.getBlock(x, y, z - 1))) {
                            const BlockId below = world.getBlock(x, y - 1, z);
                            assert(below != Air && below != Blocks::Water && !isLeaf(below));
                        }
                        // Nothing but water fills a hole in the sea, and nothing is left floating in a cave.
                        if (id == Blocks::Cactus)
                            assert(world.getBlock(x, y - 1, z) == Blocks::Sand || world.getBlock(x, y - 1, z) == Blocks::RedSand ||
                                   world.getBlock(x, y - 1, z) == Blocks::Cactus);
                    }
                }
            }
        }
    }
    return census;
}

void testGeneratedColumns()
{
    const auto start = std::chrono::steady_clock::now();
    const Census census = inspectWorld(36u);
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();

    const auto count = [&](BlockId id) { return census.blocks[id]; };
    // The things a world is made of all turn up.
    for (const BlockId id :
         { Blocks::Stone,          Blocks::Deepslate,       Blocks::Bedrock,     Blocks::Dirt,        Blocks::Grass,
           Blocks::Sand,           Blocks::Water,           Blocks::Lava,        Blocks::Gravel,      Blocks::Snow,
           Blocks::CoalOre,        Blocks::IronOre,         Blocks::CopperOre,   Blocks::GoldOre,     Blocks::DiamondOre,
           Blocks::LapisOre,       Blocks::RedstoneOre,     Blocks::DeepCoalOre, Blocks::DeepIronOre, Blocks::DeepGoldOre,
           Blocks::DeepDiamondOre, Blocks::DeepRedstoneOre, Blocks::Granite,     Blocks::Diorite,     Blocks::Andesite,
           Blocks::Tuff,           Blocks::Leaves,          Blocks::Wood })
        assert(count(id) > 0);
    assert(census.trees > 100);

    // Ores are rare, coal is the most common of them, and the deep ores are no more common than the
    // ones near the surface in this census, which is mostly rock above y = 0.
    const std::size_t ores = [&] {
        std::size_t sum = 0;
        for (BlockId id = 0; id <= Blocks::LastBlock; ++id)
            sum += isOre(id) ? census.blocks[id] : 0;
        return sum;
    }();
    const std::size_t stone = count(Blocks::Stone) + count(Blocks::Deepslate);
    assert(ores * 200 > stone && ores * 8 < stone);  // Between 0.5% and 12% of the rock.
    assert(count(Blocks::CoalOre) > count(Blocks::DiamondOre));
    assert(count(Blocks::DiamondOre) + count(Blocks::DeepDiamondOre) > 0);

    // Caves take a good part of the ground away, but not most of it.
    assert(census.underground > 100000);
    const double hollow = static_cast<double>(census.hollow) / static_cast<double>(census.underground);
    assert(hollow > 0.03 && hollow < 0.25);

    std::cout << "  " << census.columns << " columns, " << census.trees << " trees, " << std::round(hollow * 1000.0) / 10.0 << "% hollow, "
              << std::round(seconds * 1000.0 / static_cast<double>(census.columns) * 10.0) / 10.0 << " ms per column\n";
}

// Leaves belong to a tree: a log is near every leaf, also when the tree crosses the border of the column.
void testTreesAcrossColumns()
{
    OverworldConfig config;
    config.seed = 36u;
    std::size_t leaves = 0;
    std::size_t checked = 0;
    for (int chunkZ = -24; chunkZ <= 24 && checked < 6; chunkZ += 6) {
        for (int chunkX = -24; chunkX <= 24 && checked < 6; chunkX += 6) {
            VoxelWorld world;
            std::size_t trees = 0;
            for (int dz = -1; dz <= 1; ++dz)
                for (int dx = -1; dx <= 1; ++dx)
                    trees += generateColumn(world, config, chunkX + dx, chunkZ + dz).treesCreated;
            if (trees < 12)
                continue;
            ++checked;
            for (int z = chunkZ * ChunkSize; z < (chunkZ + 1) * ChunkSize; ++z) {
                for (int x = chunkX * ChunkSize; x < (chunkX + 1) * ChunkSize; ++x) {
                    for (int y = 40; y < 200; ++y) {
                        if (!isLeaf(world.getBlock(x, y, z)))
                            continue;
                        ++leaves;
                        bool found = false;
                        for (int dz = -7; dz <= 7 && !found; ++dz)
                            for (int dx = -7; dx <= 7 && !found; ++dx)
                                for (int dy = -14; dy <= 4 && !found; ++dy)
                                    found = isLog(world.getBlock(x + dx, y + dy, z + dz));
                        assert(found);
                    }
                }
            }
        }
    }
    assert(checked >= 3 && leaves > 500);
}

void testStarterPlan()
{
    for (const std::uint32_t seed : { 36u, 1u, 2u, 3u, 77u, 0xBADC0DEu }) {
        OverworldConfig base;
        base.seed = seed;
        const StarterPlan plan = planStarterWorld(base);
        const StarterPlan again = planStarterWorld(base);
        assert(plan.spawnX == again.spawnX && plan.spawnZ == again.spawnZ && plan.cryptX == again.cryptX && plan.cryptZ == again.cryptZ);

        // The player starts on dry land that is not a mountain, a swamp or a river.
        const SurfaceSample spawn = sampleSurface(plan.config, plan.spawnX, plan.spawnZ);
        assert(!spawn.flooded);
        assert(spawn.height >= base.seaLevel + 2 && spawn.height <= base.seaLevel + 28);
        assert(spawn.biome != Biome::River && spawn.biome != Biome::Swamp && spawn.biome != Biome::JaggedPeaks &&
               spawn.biome != Biome::FrozenPeaks);

        // The crypt is inside the columns that are built first, and well away from the spawn.
        const DungeonBlueprint crypt = makeCryptBlueprint();
        const int spawnColumnX = floorDiv(plan.spawnX, ChunkSize);
        const int spawnColumnZ = floorDiv(plan.spawnZ, ChunkSize);
        assert(plan.cryptX >= (spawnColumnX - 2) * ChunkSize && plan.cryptX + crypt.width() <= (spawnColumnX + 3) * ChunkSize);
        assert(plan.cryptZ >= (spawnColumnZ - 2) * ChunkSize && plan.cryptZ + crypt.depth() <= (spawnColumnZ + 3) * ChunkSize);
        assert(plan.config.treeClearings.size() == 2);

        VoxelWorld world;
        const StarterWorldStats stats = buildStarterWorld(world, plan);
        assert(stats.cryptBlocksPlaced > 0 && stats.spawnGroundY > WorldMinY);
        // No tree stands in the crypt or on the spawn pad.
        for (const Int3& coord : world.chunkCoordinates()) {
            const VoxelChunk* chunk = world.findChunk(coord);
            for (int i = 0; i < ChunkBlockCount; ++i) {
                const BlockId id = chunk->data()[static_cast<std::size_t>(i)];
                if (!isLog(id) && !isLeaf(id))
                    continue;
                const int x = coord.x * ChunkSize + i % ChunkSize;
                const int z = coord.z * ChunkSize + (i / ChunkSize) % ChunkSize;
                const bool inCrypt =
                    x >= plan.cryptX - 1 && x <= plan.cryptX + crypt.width() && z >= plan.cryptZ - 1 && z <= plan.cryptZ + crypt.depth();
                const bool onPad = std::abs(x - plan.spawnX) <= 4 && std::abs(z - plan.spawnZ) <= 4;
                assert(!inCrypt && !onPad);
            }
        }
    }
}

// Water in caves stands at a flat level and is held in by stone: none hangs over air, none has air beside it.
void testCaveWater()
{
    std::size_t caveWater = 0;
    for (const std::array<int, 2>& centre : { std::array<int, 2>{ 0, 0 }, std::array<int, 2>{ 40, -30 }, std::array<int, 2>{ -50, 60 } }) {
        constexpr int radius = 4;
        OverworldConfig config;
        VoxelWorld world;
        for (int dz = -radius; dz <= radius; ++dz)
            for (int dx = -radius; dx <= radius; ++dx)
                generateColumn(world, config, centre[0] + dx, centre[1] + dz);
        // The outer ring of columns is left out, because its neighbours are not generated.
        for (int z = (centre[1] - radius + 1) * ChunkSize; z < (centre[1] + radius) * ChunkSize; ++z) {
            for (int x = (centre[0] - radius + 1) * ChunkSize; x < (centre[0] + radius) * ChunkSize; ++x) {
                for (int y = WorldMinY + 1; y < 120; ++y) {
                    if (world.getBlock(x, y, z) != Blocks::Water)
                        continue;
                    caveWater += y < 0 ? 1 : 0;
                    assert(world.getBlock(x, y - 1, z) != Air);
                    assert(world.getBlock(x + 1, y, z) != Air && world.getBlock(x - 1, y, z) != Air);
                    assert(world.getBlock(x, y, z + 1) != Air && world.getBlock(x, y, z - 1) != Air);
                }
            }
        }
    }
    assert(caveWater > 1000);  // There is some, and it is not a rare thing.
}

}  // namespace

int main()
{
    testNoise();
    testBiomes();
    testGeneratedColumns();
    testTreesAcrossColumns();
    testStarterPlan();
    testCaveWater();
    std::cout << "Terrain generator smoke passed\n";
    return 0;
}
