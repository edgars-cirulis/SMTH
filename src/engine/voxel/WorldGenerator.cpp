#include "WorldGenerator.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>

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

float lattice(std::uint32_t seed, int x, int z) noexcept
{
    return static_cast<float>(hash2D(seed, x, z) & 0x00ffffffu) / static_cast<float>(0x00ffffffu);
}

float smooth(float value) noexcept
{
    return value * value * (3.0f - 2.0f * value);
}

float valueNoise(std::uint32_t seed, float x, float z)
{
    const int ix = static_cast<int>(std::floor(x));
    const int iz = static_cast<int>(std::floor(z));
    const float fx = smooth(x - static_cast<float>(ix));
    const float fz = smooth(z - static_cast<float>(iz));
    const float a = lattice(seed, ix, iz);
    const float b = lattice(seed, ix + 1, iz);
    const float c = lattice(seed, ix, iz + 1);
    const float d = lattice(seed, ix + 1, iz + 1);
    const float lower = a + (b - a) * fx;
    const float upper = c + (d - c) * fx;
    return lower + (upper - lower) * fz;
}

enum class Biome : std::uint8_t { Meadow, Forest, Dryland, Shore, Snowfield };

struct TerrainSample {
    int height = 0;
    float temperature = 0.5f;
    float moisture = 0.5f;
    Biome biome = Biome::Meadow;
};

struct OverworldBlockIds {
    BlockId grass = Air;
    BlockId dirt = Air;
    BlockId stone = Air;
    BlockId sand = Air;
    BlockId clay = Air;
    BlockId snow = Air;
    BlockId moss = Air;
    BlockId wood = Air;
    BlockId leaves = Air;
    BlockId pineLeaves = Air;
    BlockId autumnLeaves = Air;
};

OverworldBlockIds resolveBlockIds(const BlockRegistry& blocks, bool requireVegetation)
{
    OverworldBlockIds ids{
        .grass = blocks.find("grass"),
        .dirt = blocks.find("dirt"),
        .stone = blocks.find("stone"),
        .sand = blocks.find("sand"),
        .clay = blocks.find("clay"),
        .snow = blocks.find("snow"),
        .moss = blocks.find("moss"),
        .wood = blocks.find("wood"),
        .leaves = blocks.find("leaves"),
        .pineLeaves = blocks.find("pine_leaves"),
        .autumnLeaves = blocks.find("autumn_leaves"),
    };

    const bool terrainBlocksMissing =
        ids.grass == Air || ids.dirt == Air || ids.stone == Air || ids.sand == Air || ids.clay == Air || ids.snow == Air || ids.moss == Air;
    const bool vegetationBlocksMissing =
        requireVegetation && (ids.wood == Air || ids.leaves == Air || ids.pineLeaves == Air || ids.autumnLeaves == Air);
    if (terrainBlocksMissing || vegetationBlocksMissing)
        throw std::invalid_argument("Overworld generation requires the standard terrain and vegetation block definitions");

    return ids;
}

TerrainSample sampleTerrain(const OverworldConfig& config, int worldX, int worldZ)
{
    // Large, low-frequency landforms carry most of the elevation. Smaller
    // octaves add detail without producing a noisy, staircase-like surface.
    const float continental = valueNoise(config.seed, static_cast<float>(worldX) * 0.014f, static_cast<float>(worldZ) * 0.014f);
    const float hills = valueNoise(config.seed ^ 0x9e3779b9u, static_cast<float>(worldX) * 0.032f, static_cast<float>(worldZ) * 0.032f);
    const float detail = valueNoise(config.seed ^ 0x85ebca6bu, static_cast<float>(worldX) * 0.075f, static_cast<float>(worldZ) * 0.075f);
    const float elevation = continental * 0.68f + hills * 0.25f + detail * 0.07f;

    TerrainSample sample{};
    sample.height =
        std::max(2, config.baseHeight + static_cast<int>(std::lround((elevation - 0.5f) * static_cast<float>(config.heightVariation))));

    const float temperatureNoise =
        valueNoise(config.seed ^ 0x68bc21ebu, static_cast<float>(worldX) * 0.010f, static_cast<float>(worldZ) * 0.010f);
    // A broad north/south climate gradient creates distinct warm and cool
    // regions; low-frequency noise softens the transition between them.
    sample.temperature = std::clamp(0.58f - static_cast<float>(worldZ) * 0.006f + (temperatureNoise - 0.5f) * 0.24f, 0.0f, 1.0f);
    sample.moisture = valueNoise(config.seed ^ 0x02e5be93u, static_cast<float>(worldX) * 0.013f, static_cast<float>(worldZ) * 0.013f);

    if (sample.height >= config.baseHeight + 1 && sample.temperature < 0.48f)
        sample.biome = Biome::Snowfield;
    else if (sample.height <= config.baseHeight - 2 && sample.moisture < 0.43f)
        sample.biome = Biome::Shore;
    else if (sample.moisture > 0.60f)
        sample.biome = Biome::Forest;
    else if (sample.moisture < 0.28f)
        sample.biome = Biome::Dryland;
    else
        sample.biome = Biome::Meadow;
    return sample;
}

void ensureChunkColumn(VoxelWorld& world, Int3 coordinate, WorldGenerationStats& stats)
{
    for (int y = 0; y <= 1; ++y) {
        const Int3 chunkCoordinate{ coordinate.x, y, coordinate.z };
        if (!world.findChunk(chunkCoordinate)) {
            world.ensureChunk(chunkCoordinate);
            ++stats.chunksCreated;
        }
    }
}

void generateTerrainColumn(VoxelWorld& world,
                           const OverworldBlockIds& blockIds,
                           const OverworldConfig& config,
                           Int3 chunkCoordinate,
                           WorldGenerationStats& stats)
{
    const int firstX = chunkCoordinate.x * ChunkSize;
    const int firstZ = chunkCoordinate.z * ChunkSize;

    for (int localZ = 0; localZ < ChunkSize; ++localZ) {
        for (int localX = 0; localX < ChunkSize; ++localX) {
            const int worldX = firstX + localX;
            const int worldZ = firstZ + localZ;
            const TerrainSample sample = sampleTerrain(config, worldX, worldZ);
            const int height = std::min(ChunkSize * 2 - 7, sample.height);

            BlockId surface = blockIds.grass;
            BlockId subsurface = blockIds.dirt;
            switch (sample.biome) {
                case Biome::Shore:
                    surface = blockIds.sand;
                    subsurface = surface;
                    break;
                case Biome::Dryland:
                    surface = blockIds.sand;
                    subsurface = blockIds.clay;
                    break;
                case Biome::Snowfield:
                    surface = blockIds.snow;
                    subsurface = blockIds.stone;
                    break;
                case Biome::Forest:
                    if (sample.moisture > 0.78f)
                        surface = blockIds.moss;
                    break;
                case Biome::Meadow:
                    break;
            }

            for (int y = 0; y <= height; ++y) {
                BlockId block = blockIds.stone;
                if (y == height)
                    block = surface;
                else if (y >= height - 3)
                    block = subsurface;
                if (world.setBlock(worldX, y, worldZ, block))
                    ++stats.blocksWritten;
            }
        }
    }
}

int treeSpawnChance(const TerrainSample& sample) noexcept
{
    if (sample.temperature > 0.63f)
        return 24;

    switch (sample.biome) {
        case Biome::Forest:
            return 42;
        case Biome::Meadow:
            return 15;
        case Biome::Dryland:
            return 3;
        case Biome::Snowfield:
            return 9;
        case Biome::Shore:
            return 0;
    }
    return 0;
}

void placeTree(VoxelWorld& world,
               const OverworldBlockIds& blockIds,
               int worldX,
               int worldZ,
               const TerrainSample& sample,
               std::uint32_t jitter,
               WorldGenerationStats& stats)
{
    const int ground = sample.height;
    const int trunkHeight = 4 + static_cast<int>((jitter >> 24) % 3u);
    const BlockId wood = blockIds.wood;

    for (int y = 1; y <= trunkHeight; ++y) {
        if (world.setBlock(worldX, ground + y, worldZ, wood))
            ++stats.blocksWritten;
    }

    const bool conifer = sample.temperature < 0.49f;
    const bool autumn = !conifer && sample.temperature > 0.63f;
    const BlockId leaves = conifer ? blockIds.pineLeaves : (autumn ? blockIds.autumnLeaves : blockIds.leaves);
    const int crownY = ground + trunkHeight;

    const auto placeLeaf = [&](int x, int y, int z) {
        if (world.getBlock(x, y, z) == Air && world.setBlock(x, y, z, leaves))
            ++stats.blocksWritten;
    };

    if (conifer) {
        for (int layer = 0; layer < 5; ++layer) {
            const int y = crownY - 2 + layer;
            const int radius = std::max(0, 2 - layer / 2);
            for (int offsetZ = -radius; offsetZ <= radius; ++offsetZ) {
                for (int offsetX = -radius; offsetX <= radius; ++offsetX) {
                    if (std::abs(offsetX) + std::abs(offsetZ) > radius + 1)
                        continue;
                    placeLeaf(worldX + offsetX, y, worldZ + offsetZ);
                }
            }
        }
    } else {
        for (int offsetY = -1; offsetY <= 2; ++offsetY) {
            const int radius = offsetY == 2 ? 1 : 2;
            for (int offsetZ = -radius; offsetZ <= radius; ++offsetZ) {
                for (int offsetX = -radius; offsetX <= radius; ++offsetX) {
                    if (std::abs(offsetX) + std::abs(offsetZ) > radius + 1)
                        continue;
                    placeLeaf(worldX + offsetX, crownY + offsetY, worldZ + offsetZ);
                }
            }
        }
    }

    ++stats.treesCreated;
}

void generateTreesForColumn(VoxelWorld& world,
                            const OverworldBlockIds& blockIds,
                            const OverworldConfig& config,
                            Int3 chunkCoordinate,
                            WorldGenerationStats& stats)
{
    if (!config.generateTrees)
        return;

    // Candidate positions are anchored to world coordinates. Every chunk owns
    // one non-overlapping candidate region, so generation order is stable.
    const int firstX = chunkCoordinate.x * ChunkSize;
    const int firstZ = chunkCoordinate.z * ChunkSize;
    for (int gridZ = firstZ + 4; gridZ < firstZ + ChunkSize; gridZ += 4) {
        for (int gridX = firstX + 4; gridX < firstX + ChunkSize; gridX += 4) {
            const std::uint32_t jitter = hash2D(config.seed ^ 0xa511e9b3u, gridX, gridZ);
            const int worldX = gridX + static_cast<int>(jitter % 3u) - 1;
            const int worldZ = gridZ + static_cast<int>((jitter >> 8) % 3u) - 1;
            const TerrainSample sample = sampleTerrain(config, worldX, worldZ);
            if (static_cast<int>((jitter >> 16) % 100u) >= treeSpawnChance(sample))
                continue;

            placeTree(world, blockIds, worldX, worldZ, sample, jitter, stats);
        }
    }
}

}  // namespace

WorldGenerationStats WorldGenerator::generateOverworld(VoxelWorld& world, const BlockRegistry& blocks, const OverworldConfig& config)
{
    WorldGenerationStats stats{};
    if (config.minChunkX > config.maxChunkX || config.minChunkZ > config.maxChunkZ)
        return stats;

    const OverworldBlockIds blockIds = resolveBlockIds(blocks, config.generateTrees);

    // Create the complete region first, then terrain, then vegetation. Keeping
    // these phases stable prevents tree placement from depending on traversal
    // order when a feature crosses a chunk boundary.
    for (int chunkZ = config.minChunkZ; chunkZ <= config.maxChunkZ; ++chunkZ) {
        for (int chunkX = config.minChunkX; chunkX <= config.maxChunkX; ++chunkX)
            ensureChunkColumn(world, { chunkX, 0, chunkZ }, stats);
    }

    for (int chunkZ = config.minChunkZ; chunkZ <= config.maxChunkZ; ++chunkZ) {
        for (int chunkX = config.minChunkX; chunkX <= config.maxChunkX; ++chunkX)
            generateTerrainColumn(world, blockIds, config, { chunkX, 0, chunkZ }, stats);
    }

    for (int chunkZ = config.minChunkZ; chunkZ <= config.maxChunkZ; ++chunkZ) {
        for (int chunkX = config.minChunkX; chunkX <= config.maxChunkX; ++chunkX)
            generateTreesForColumn(world, blockIds, config, { chunkX, 0, chunkZ }, stats);
    }

    return stats;
}

WorldGenerationStats WorldGenerator::generateChunk(VoxelWorld& world,
                                                   const BlockRegistry& blocks,
                                                   const OverworldConfig& config,
                                                   Int3 chunkCoord)
{
    WorldGenerationStats stats{};
    if (chunkCoord.y != 0)
        return stats;

    const OverworldBlockIds blockIds = resolveBlockIds(blocks, config.generateTrees);
    ensureChunkColumn(world, chunkCoord, stats);
    generateTerrainColumn(world, blockIds, config, chunkCoord, stats);
    generateTreesForColumn(world, blockIds, config, chunkCoord, stats);
    return stats;
}

}  // namespace Engine::Voxel
