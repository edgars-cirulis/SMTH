#include "WorldGenerator.hpp"

#include "Blocks.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace Engine::Voxel {
namespace {

std::uint32_t hash2D(std::uint32_t seed, int x, int z) noexcept
{
    std::uint32_t hash = seed;
    hash ^= static_cast<std::uint32_t>(x) * 0x8da6b343u;
    hash ^= static_cast<std::uint32_t>(z) * 0xd8163841u;
    hash ^= hash >> 16;
    hash *= 0x7feb352du;
    hash ^= hash >> 15;
    hash *= 0x846ca68bu;
    hash ^= hash >> 16;
    return hash;
}

float latticeValue(std::uint32_t seed, int x, int z) noexcept
{
    return static_cast<float>(hash2D(seed, x, z) & 0x00ffffffu) / static_cast<float>(0x00ffffffu);
}

float smoothstep(float value) noexcept
{
    return value * value * (3.0f - 2.0f * value);
}

// Smoothly interpolated value noise in [0, 1], sampled at (x, z) * frequency.
float valueNoise(std::uint32_t seed, int x, int z, double frequency)
{
    const double sx = static_cast<double>(x) * frequency;
    const double sz = static_cast<double>(z) * frequency;
    const int ix = static_cast<int>(std::floor(sx));
    const int iz = static_cast<int>(std::floor(sz));
    const float fx = smoothstep(static_cast<float>(sx - ix));
    const float fz = smoothstep(static_cast<float>(sz - iz));
    const float a = latticeValue(seed, ix, iz);
    const float b = latticeValue(seed, ix + 1, iz);
    const float c = latticeValue(seed, ix, iz + 1);
    const float d = latticeValue(seed, ix + 1, iz + 1);
    const float lower = a + (b - a) * fx;
    const float upper = c + (d - c) * fx;
    return lower + (upper - lower) * fz;
}

// Lakes appear where the lake field drops below the threshold; the basin gets
// deeper the further it drops.
constexpr float kLakeThreshold = 0.47f;
constexpr float kLakeDepth = 45.0f;

enum class Biome : std::uint8_t { Meadow, Forest, Dryland, Shore, Snowfield };

struct TerrainSample {
    int height = 0;
    bool underwater = false;  // The top block is below the sea level.
    bool beach = false;       // Within a block of the sea level.
    float temperature = 0.5f;
    float moisture = 0.5f;
    Biome biome = Biome::Meadow;
};

TerrainSample sampleTerrain(const OverworldConfig& config, int x, int z)
{
    // Low-frequency landforms carry most of the elevation; the smaller octaves
    // add detail without turning slopes into noisy staircases.
    const float continental = valueNoise(config.seed, x, z, 0.0014);
    const float hills = valueNoise(config.seed ^ 0x9e3779b9u, x, z, 0.0065);
    const float detail = valueNoise(config.seed ^ 0x85ebca6bu, x, z, 0.035);
    const float elevation = continental * 0.68f + hills * 0.25f + detail * 0.07f;

    // Round basins are dug into the land. They fade out around the starter
    // area so that spawning on dry land is guaranteed.
    const float lakeField =
        valueNoise(config.seed ^ 0x2c1b3c6du, x, z, 0.012) * 0.8f + valueNoise(config.seed ^ 0x297a2d39u, x, z, 0.045) * 0.2f;
    const float dryDistance = std::hypot(float(x - config.dryCenterX), float(z - config.dryCenterZ));
    const float lakeFade = std::clamp((dryDistance - float(config.dryRadius)) / 24.0f, 0.0f, 1.0f);
    const float basin = std::max(0.0f, kLakeThreshold - lakeField) * lakeFade;

    TerrainSample sample{};
    const float rawHeight = float(config.baseHeight) + (elevation - 0.5f) * float(config.heightVariation) - basin * kLakeDepth;
    sample.height = std::clamp(static_cast<int>(std::lround(rawHeight)), WorldMinY + 8, WorldMaxY - 16);
    sample.underwater = sample.height < config.seaLevel;
    sample.beach = !sample.underwater && sample.height <= config.seaLevel + 1;

    // Broad climate regions, plus a medium-scale term that creates transition
    // belts close to the spawn point.
    const float climate = valueNoise(config.seed ^ 0x68bc21ebu, x, z, 0.0007);
    const float climateDetail = valueNoise(config.seed ^ 0x4f1bbcdcu, x, z, 0.020);
    sample.temperature = std::clamp(0.50f + (climate - 0.5f) * 0.70f + (climateDetail - 0.5f) * 1.35f, 0.0f, 1.0f);
    sample.moisture = valueNoise(config.seed ^ 0x02e5be93u, x, z, 0.0011);

    if (sample.temperature < 0.48f)
        sample.biome = Biome::Snowfield;
    else if (sample.height <= config.baseHeight - 4 && sample.moisture < 0.30f)
        sample.biome = Biome::Shore;
    else if (sample.moisture > 0.52f)
        sample.biome = Biome::Forest;
    else if (sample.moisture < 0.22f)
        sample.biome = Biome::Dryland;
    else
        sample.biome = Biome::Meadow;
    return sample;
}

struct SurfaceLayers {
    BlockId top;
    BlockId below;  // The three blocks under the top one.
};

SurfaceLayers surfaceLayers(const TerrainSample& sample)
{
    if (sample.underwater || sample.beach)
        return { Blocks::Sand, Blocks::Sand };
    switch (sample.biome) {
        case Biome::Shore:
            return { Blocks::Sand, Blocks::Sand };
        case Biome::Dryland:
            return { Blocks::Sand, Blocks::Clay };
        case Biome::Snowfield:
            return { Blocks::Snow, Blocks::Stone };
        case Biome::Forest:
            return { sample.moisture > 0.78f ? Blocks::Moss : Blocks::Grass, Blocks::Dirt };
        case Biome::Meadow:
            break;
    }
    return { Blocks::Grass, Blocks::Dirt };
}

void generateTerrain(VoxelWorld& world, const OverworldConfig& config, int firstX, int firstZ, WorldGenerationStats& stats)
{
    for (int z = firstZ; z < firstZ + ChunkSize; ++z) {
        for (int x = firstX; x < firstX + ChunkSize; ++x) {
            const TerrainSample sample = sampleTerrain(config, x, z);
            const SurfaceLayers layers = surfaceLayers(sample);
            for (int y = WorldMinY; y <= sample.height; ++y) {
                const BlockId block = y == sample.height ? layers.top : (y >= sample.height - 3 ? layers.below : Blocks::Stone);
                if (world.setBlock(x, y, z, block))
                    ++stats.blocksWritten;
            }
            for (int y = sample.height + 1; y < config.seaLevel; ++y)
                if (world.setBlock(x, y, z, Blocks::Water))
                    ++stats.blocksWritten;
        }
    }
}

int treeSpawnPercent(const TerrainSample& sample) noexcept
{
    if (sample.underwater || sample.beach)
        return 0;
    if (sample.temperature > 0.60f)
        return 24;

    switch (sample.biome) {
        case Biome::Forest:
            return 42;
        case Biome::Meadow:
            return 22;
        case Biome::Dryland:
            return 6;
        case Biome::Snowfield:
            return 12;
        case Biome::Shore:
            break;
    }
    return 0;
}

// `random` is the hash of the tree's cell; different bits drive different traits.
void placeTree(VoxelWorld& world, int rootX, int rootZ, const TerrainSample& sample, std::uint32_t random, WorldGenerationStats& stats)
{
    const bool conifer = sample.temperature < 0.49f;
    const bool autumn = !conifer && sample.temperature > 0.60f;
    const BlockId wood = conifer ? Blocks::PineWood : ((random & 0x7u) == 0u ? Blocks::BirchWood : Blocks::Wood);
    const BlockId leaves = conifer ? Blocks::PineLeaves : (autumn ? Blocks::AutumnLeaves : Blocks::Leaves);
    const int trunkHeight = 4 + static_cast<int>((random >> 24) % 3u);
    const int crownY = sample.height + trunkHeight;

    for (int y = sample.height + 1; y <= crownY; ++y)
        if (world.setBlock(rootX, y, rootZ, wood))
            ++stats.blocksWritten;

    // A square of leaves with its far corners cut off.
    const auto placeLeafLayer = [&](int y, int radius) {
        for (int dz = -radius; dz <= radius; ++dz)
            for (int dx = -radius; dx <= radius; ++dx)
                if (std::abs(dx) + std::abs(dz) <= radius + 1 && world.getBlock(rootX + dx, y, rootZ + dz) == Air &&
                    world.setBlock(rootX + dx, y, rootZ + dz, leaves))
                    ++stats.blocksWritten;
    };

    if (conifer) {
        for (int layer = 0; layer < 5; ++layer)
            placeLeafLayer(crownY - 2 + layer, std::max(0, 2 - layer / 2));
    } else {
        for (int offset = -1; offset <= 2; ++offset)
            placeLeafLayer(crownY + offset, offset == 2 ? 1 : 2);
    }
    ++stats.treesCreated;
}

void generateTrees(VoxelWorld& world, const OverworldConfig& config, int firstX, int firstZ, WorldGenerationStats& stats)
{
    // One candidate per 4x4 cell, jittered by one block. The margin of the
    // column is left empty so that a canopy stays inside it.
    for (int cellZ = firstZ + 4; cellZ < firstZ + ChunkSize; cellZ += 4) {
        for (int cellX = firstX + 4; cellX < firstX + ChunkSize; cellX += 4) {
            const std::uint32_t random = hash2D(config.seed ^ 0xa511e9b3u, cellX, cellZ);
            const int x = cellX + static_cast<int>(random % 3u) - 1;
            const int z = cellZ + static_cast<int>((random >> 8) % 3u) - 1;
            const TerrainSample sample = sampleTerrain(config, x, z);
            if (static_cast<int>((random >> 16) % 100u) < treeSpawnPercent(sample))
                placeTree(world, x, z, sample, random, stats);
        }
    }
}

}  // namespace

WorldGenerationStats generateColumn(VoxelWorld& world, const OverworldConfig& config, int chunkX, int chunkZ)
{
    WorldGenerationStats stats{};
    for (int y = TerrainMinChunkY; y <= TerrainMaxChunkY; ++y) {
        if (!world.findChunk({ chunkX, y, chunkZ })) {
            world.ensureChunk({ chunkX, y, chunkZ });
            ++stats.chunksCreated;
        }
    }

    const int firstX = chunkX * ChunkSize;
    const int firstZ = chunkZ * ChunkSize;
    generateTerrain(world, config, firstX, firstZ, stats);
    if (config.generateTrees)
        generateTrees(world, config, firstX, firstZ, stats);
    return stats;
}

}  // namespace Engine::Voxel
