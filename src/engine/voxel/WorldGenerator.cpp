#include "WorldGenerator.hpp"

#include <algorithm>
#include <cmath>

namespace Engine::Voxel {
namespace {
std::uint32_t hash2D(std::uint32_t seed, int x, int z)
{
    std::uint32_t h = seed;
    h ^= static_cast<std::uint32_t>(x) * 0x8da6b343u;
    h ^= static_cast<std::uint32_t>(z) * 0xd8163841u;
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    h ^= h >> 16;
    return h;
}

float lattice(std::uint32_t seed, int x, int z)
{
    return float(hash2D(seed, x, z) & 0x00ffffffu) / float(0x00ffffffu);
}

float smooth(float t)
{
    return t * t * (3.0f - 2.0f * t);
}

float valueNoise(std::uint32_t seed, float x, float z)
{
    const int ix = static_cast<int>(std::floor(x));
    const int iz = static_cast<int>(std::floor(z));
    const float fx = smooth(x - float(ix));
    const float fz = smooth(z - float(iz));
    const float a = lattice(seed, ix, iz);
    const float b = lattice(seed, ix + 1, iz);
    const float c = lattice(seed, ix, iz + 1);
    const float d = lattice(seed, ix + 1, iz + 1);
    const float ab = a + (b - a) * fx;
    const float cd = c + (d - c) * fx;
    return ab + (cd - ab) * fz;
}

enum class Biome : std::uint8_t { Meadow, Forest, Dryland, Shore, Snowfield };

struct TerrainSample {
    int height = 0;
    float temperature = 0.5f;
    float moisture = 0.5f;
    Biome biome = Biome::Meadow;
};

TerrainSample sampleTerrain(const OverworldConfig& cfg, int worldX, int worldZ)
{
    // Large, low-frequency landforms carry most of the elevation. The two
    // smaller octaves add gentle variation without the noisy staircase look
    // that came from giving high-frequency noise too much weight.
    const float continental = valueNoise(cfg.seed, float(worldX) * 0.014f, float(worldZ) * 0.014f);
    const float hills = valueNoise(cfg.seed ^ 0x9e3779b9u, float(worldX) * 0.032f, float(worldZ) * 0.032f);
    const float detail = valueNoise(cfg.seed ^ 0x85ebca6bu, float(worldX) * 0.075f, float(worldZ) * 0.075f);
    const float elevation = continental * 0.68f + hills * 0.25f + detail * 0.07f;

    TerrainSample sample{};
    sample.height = std::max(2, cfg.baseHeight + int(std::lround((elevation - 0.5f) * float(cfg.heightVariation))));
    const float temperatureNoise = valueNoise(cfg.seed ^ 0x68bc21ebu, float(worldX) * 0.010f, float(worldZ) * 0.010f);
    // A broad north/south climate gradient guarantees distinct warm and cool
    // regions in the finite starter map; low-frequency noise breaks up the bands.
    sample.temperature = std::clamp(0.58f - float(worldZ) * 0.006f + (temperatureNoise - 0.5f) * 0.24f, 0.0f, 1.0f);
    sample.moisture = valueNoise(cfg.seed ^ 0x02e5be93u, float(worldX) * 0.013f, float(worldZ) * 0.013f);

    if (sample.height >= cfg.baseHeight + 1 && sample.temperature < 0.48f)
        sample.biome = Biome::Snowfield;
    else if (sample.height <= cfg.baseHeight - 2 && sample.moisture < 0.43f)
        sample.biome = Biome::Shore;
    else if (sample.moisture > 0.60f)
        sample.biome = Biome::Forest;
    else if (sample.moisture < 0.28f)
        sample.biome = Biome::Dryland;
    else
        sample.biome = Biome::Meadow;
    return sample;
}

}  // namespace

WorldGenerationStats WorldGenerator::generateOverworld(VoxelWorld& world, const BlockRegistry& blocks, const OverworldConfig& config)
{
    WorldGenerationStats stats{};
    if (config.minChunkX > config.maxChunkX || config.minChunkZ > config.maxChunkZ)
        return stats;

    const int firstX = config.minChunkX * ChunkSize;
    const int lastX = (config.maxChunkX + 1) * ChunkSize;
    const int firstZ = config.minChunkZ * ChunkSize;
    const int lastZ = (config.maxChunkZ + 1) * ChunkSize;

    for (int cz = config.minChunkZ; cz <= config.maxChunkZ; ++cz) {
        for (int cx = config.minChunkX; cx <= config.maxChunkX; ++cx) {
            for (int cy = 0; cy <= 1; ++cy) {
                const Int3 coordinate{ cx, cy, cz };
                if (!world.findChunk(coordinate)) {
                    world.ensureChunk(coordinate);
                    ++stats.chunksCreated;
                }
            }
        }
    }

    for (int z = firstZ; z < lastZ; ++z) {
        for (int x = firstX; x < lastX; ++x) {
            const TerrainSample sample = sampleTerrain(config, x, z);
            const int height = std::min(ChunkSize * 2 - 7, sample.height);
            BlockId surface = blocks.find("grass");
            BlockId subsurface = blocks.find("dirt");
            if (sample.biome == Biome::Shore) {
                surface = blocks.find("sand");
                subsurface = blocks.find("sand");
            } else if (sample.biome == Biome::Dryland) {
                surface = blocks.find("sand");
                subsurface = blocks.find("clay");
            } else if (sample.biome == Biome::Snowfield) {
                surface = blocks.find("snow");
                subsurface = blocks.find("stone");
            } else if (sample.biome == Biome::Forest && sample.moisture > 0.78f) {
                surface = blocks.find("moss");
            }

            for (int y = 0; y <= height; ++y) {
                BlockId id = blocks.find("stone");
                if (y == height)
                    id = surface;
                else if (y >= height - 3)
                    id = subsurface;
                if (world.setBlock(x, y, z, id))
                    ++stats.blocksWritten;
            }
        }
    }

    if (config.generateTrees) {
        // Use the same chunk-local, world-anchored candidate grid as
        // generateChunk(). The old map-wide grid included/excluded candidates
        // at different chunk edges, so a streamed chunk could have different
        // trees from the exact same chunk in a pre-generated region.
        for (int cz = config.minChunkZ; cz <= config.maxChunkZ; ++cz) {
            for (int cx = config.minChunkX; cx <= config.maxChunkX; ++cx) {
                const int chunkFirstX = cx * ChunkSize;
                const int chunkLastX = chunkFirstX + ChunkSize;
                const int chunkFirstZ = cz * ChunkSize;
                const int chunkLastZ = chunkFirstZ + ChunkSize;
                for (int gz = chunkFirstZ + 4; gz < chunkLastZ; gz += 4) {
                    for (int gx = chunkFirstX + 4; gx < chunkLastX; gx += 4) {
                        const std::uint32_t jitter = hash2D(config.seed ^ 0xa511e9b3u, gx, gz);
                        const int x = gx + int(jitter % 3u) - 1;
                        const int z = gz + int((jitter >> 8) % 3u) - 1;
                        const TerrainSample sample = sampleTerrain(config, x, z);

                        int chance = 9;
                        if (sample.temperature > 0.63f)
                            chance = 24;
                        else if (sample.biome == Biome::Forest)
                            chance = 42;
                        else if (sample.biome == Biome::Meadow)
                            chance = 15;
                        else if (sample.biome == Biome::Dryland)
                            chance = 3;
                        else if (sample.biome == Biome::Snowfield)
                            chance = 9;
                        else
                            chance = 0;
                        if (int((jitter >> 16) % 100u) >= chance)
                            continue;

                        const int ground = sample.height;
                        const int trunkHeight = 4 + int((jitter >> 24) % 3u);
                        for (int y = 1; y <= trunkHeight; ++y) {
                            if (world.setBlock(x, ground + y, z, blocks.find("wood")))
                                ++stats.blocksWritten;
                        }

                        const bool conifer = sample.temperature < 0.49f;
                        const bool autumn = !conifer && sample.temperature > 0.63f;
                        const BlockId leaf =
                            conifer ? blocks.find("pine_leaves") : (autumn ? blocks.find("autumn_leaves") : blocks.find("leaves"));
                        const int crownY = ground + trunkHeight;

                        if (conifer) {
                            for (int layer = 0; layer < 5; ++layer) {
                                const int y = crownY - 2 + layer;
                                const int radius = std::max(0, 2 - layer / 2);
                                for (int oz = -radius; oz <= radius; ++oz) {
                                    for (int ox = -radius; ox <= radius; ++ox) {
                                        if (std::abs(ox) + std::abs(oz) > radius + 1)
                                            continue;
                                        const int wx = x + ox;
                                        const int wy = y;
                                        const int wz = z + oz;
                                        if (world.getBlock(wx, wy, wz) == Air && world.setBlock(wx, wy, wz, leaf))
                                            ++stats.blocksWritten;
                                    }
                                }
                            }
                        } else {
                            for (int oy = -1; oy <= 2; ++oy) {
                                const int radius = oy == 2 ? 1 : 2;
                                for (int oz = -radius; oz <= radius; ++oz) {
                                    for (int ox = -radius; ox <= radius; ++ox) {
                                        if (std::abs(ox) + std::abs(oz) > radius + 1)
                                            continue;
                                        const int wx = x + ox;
                                        const int wy = crownY + oy;
                                        const int wz = z + oz;
                                        if (world.getBlock(wx, wy, wz) == Air && world.setBlock(wx, wy, wz, leaf))
                                            ++stats.blocksWritten;
                                    }
                                }
                            }
                        }
                        ++stats.treesCreated;
                    }
                }
            }
        }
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

    const int firstX = chunkCoord.x * ChunkSize;
    const int lastX = firstX + ChunkSize;
    const int firstZ = chunkCoord.z * ChunkSize;
    const int lastZ = firstZ + ChunkSize;
    if (!world.findChunk({ chunkCoord.x, 0, chunkCoord.z })) {
        world.ensureChunk({ chunkCoord.x, 0, chunkCoord.z });
        ++stats.chunksCreated;
    }
    if (!world.findChunk({ chunkCoord.x, 1, chunkCoord.z })) {
        world.ensureChunk({ chunkCoord.x, 1, chunkCoord.z });
        ++stats.chunksCreated;
    }

    for (int z = firstZ; z < lastZ; ++z) {
        for (int x = firstX; x < lastX; ++x) {
            const TerrainSample sample = sampleTerrain(config, x, z);
            const int height = std::min(ChunkSize * 2 - 7, sample.height);
            BlockId surface = blocks.find("grass");
            BlockId subsurface = blocks.find("dirt");
            if (sample.biome == Biome::Shore) {
                surface = blocks.find("sand");
                subsurface = blocks.find("sand");
            } else if (sample.biome == Biome::Dryland) {
                surface = blocks.find("sand");
                subsurface = blocks.find("clay");
            } else if (sample.biome == Biome::Snowfield) {
                surface = blocks.find("snow");
                subsurface = blocks.find("stone");
            } else if (sample.biome == Biome::Forest && sample.moisture > 0.78f) {
                surface = blocks.find("moss");
            }
            for (int y = 0; y <= height; ++y) {
                BlockId id = blocks.find("stone");
                if (y == height)
                    id = surface;
                else if (y >= height - 3)
                    id = subsurface;
                if (world.setBlock(x, y, z, id))
                    ++stats.blocksWritten;
            }
        }
    }

    if (!config.generateTrees)
        return stats;

    // Keep the candidate lattice anchored in world coordinates so a chunk
    // generated now has identical trees to the same chunk in a full-world build.
    const int firstGridX = firstX + 4;
    const int firstGridZ = firstZ + 4;
    for (int gz = firstGridZ; gz < lastZ; gz += 4) {
        for (int gx = firstGridX; gx < lastX; gx += 4) {
            const std::uint32_t jitter = hash2D(config.seed ^ 0xa511e9b3u, gx, gz);
            const int x = gx + int(jitter % 3u) - 1;
            const int z = gz + int((jitter >> 8) % 3u) - 1;
            const TerrainSample sample = sampleTerrain(config, x, z);
            int chance = 9;
            if (sample.temperature > 0.63f)
                chance = 24;
            else if (sample.biome == Biome::Forest)
                chance = 42;
            else if (sample.biome == Biome::Meadow)
                chance = 15;
            else if (sample.biome == Biome::Dryland)
                chance = 3;
            else if (sample.biome == Biome::Snowfield)
                chance = 9;
            else
                chance = 0;
            if (int((jitter >> 16) % 100u) >= chance)
                continue;

            const int ground = sample.height;
            const int trunkHeight = 4 + int((jitter >> 24) % 3u);
            for (int y = 1; y <= trunkHeight; ++y) {
                if (world.setBlock(x, ground + y, z, blocks.find("wood")))
                    ++stats.blocksWritten;
            }
            const bool conifer = sample.temperature < 0.49f;
            const bool autumn = !conifer && sample.temperature > 0.63f;
            const BlockId leaf = conifer ? blocks.find("pine_leaves") : (autumn ? blocks.find("autumn_leaves") : blocks.find("leaves"));
            const int crownY = ground + trunkHeight;
            if (conifer) {
                for (int layer = 0; layer < 5; ++layer) {
                    const int y = crownY - 2 + layer;
                    const int radius = std::max(0, 2 - layer / 2);
                    for (int oz = -radius; oz <= radius; ++oz) {
                        for (int ox = -radius; ox <= radius; ++ox) {
                            if (std::abs(ox) + std::abs(oz) > radius + 1)
                                continue;
                            if (world.getBlock(x + ox, y, z + oz) == Air && world.setBlock(x + ox, y, z + oz, leaf))
                                ++stats.blocksWritten;
                        }
                    }
                }
            } else {
                for (int oy = -1; oy <= 2; ++oy) {
                    const int radius = oy == 2 ? 1 : 2;
                    for (int oz = -radius; oz <= radius; ++oz) {
                        for (int ox = -radius; ox <= radius; ++ox) {
                            if (std::abs(ox) + std::abs(oz) > radius + 1)
                                continue;
                            if (world.getBlock(x + ox, crownY + oy, z + oz) == Air && world.setBlock(x + ox, crownY + oy, z + oz, leaf))
                                ++stats.blocksWritten;
                        }
                    }
                }
            }
            ++stats.treesCreated;
        }
    }
    return stats;
}

}  // namespace Engine::Voxel
