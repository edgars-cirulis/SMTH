#include "WorldGenerator.hpp"

#include "ColumnBuffer.hpp"
#include "Features.hpp"
#include "Ponds.hpp"
#include "Village.hpp"
#include "Waystones.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace Engine::Voxel {
namespace {
constexpr int kCorners = ChunkSize / kDensityCell + 1;
constexpr int kLowestLevel = WorldMinY / kDensityCell;
constexpr int kLevels = kColumnBlocksHigh / kDensityCell + 1;
constexpr int kLavaLevel = -54;

float smooth(float value, float from, float to) noexcept
{
    const float t = std::clamp((value - from) / (to - from), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float mix(float a, float b, float t) noexcept
{
    return a + (b - a) * t;
}

struct Corner {
    ColumnShape shape;
    int x = 0;
    int z = 0;
    int ceilLevel = 0;
    int needLevel = 0;
    float open = 0.0f;
    std::array<float, kLevels> density{};
    std::array<float, kLevels> cave{};
};

float& at(std::array<float, kLevels>& values, int level) noexcept
{
    return values[static_cast<std::size_t>(level - kLowestLevel)];
}
float at(const std::array<float, kLevels>& values, int level) noexcept
{
    return values[static_cast<std::size_t>(level - kLowestLevel)];
}

float caveMargin(const TerrainModel& terrain, const Corner& corner, int y)
{
    const float depth = corner.shape.height - static_cast<float>(y);
    const float protect = (corner.shape.height < static_cast<float>(terrain.seaLevel() + 2) ? 10.0f : 5.0f) * (1.0f - corner.open);
    const float below = depth - protect;
    if (below <= 0.0f)
        return -1.0f;
    const float nearBottom = smooth(static_cast<float>(y), -60.0f, -46.0f);
    if (nearBottom <= 0.0f)
        return -1.0f;

    const double x = corner.x;
    const double z = corner.z;
    const double fy = y;

    const float cheeseValue = static_cast<float>(terrain.cheeseNoise(x, fy, z));
    const float cheeseThreshold = 0.60f + 0.14f * (1.0f - smooth(below, 10.0f, 34.0f)) * (1.0f - corner.open);
    float margin = (cheeseValue - cheeseThreshold) * 1.6f;

    const float rarity = smooth(static_cast<float>(terrain.rarityNoise(corner.x, corner.z)), -0.5f, 0.25f);
    const float a = static_cast<float>(terrain.tunnelNoiseA(x, fy, z));
    const float b = static_cast<float>(terrain.tunnelNoiseB(x, fy, z));
    const float tunnelRadius = std::sqrt(a * a + b * b);
    margin = std::max(margin, (0.055f + 0.075f * rarity - tunnelRadius) * 6.0f);

    if (below > 14.0f) {
        const float c = static_cast<float>(terrain.noodleNoiseA(x, fy, z));
        const float d = static_cast<float>(terrain.noodleNoiseB(x, fy, z));
        margin = std::max(margin, (0.030f - std::sqrt(c * c + d * d)) * 6.0f);
    }

    margin -= (1.0f - smooth(below, 0.0f, 5.0f)) * 0.35f;
    margin -= (1.0f - nearBottom) * 0.5f;
    return margin;
}

constexpr int kNoCaveWater = WorldMinY - 1;
int caveWaterLevel(const TerrainModel& terrain, int x, int z)
{
    constexpr std::array<int, 4> levels{ -34, -10, 14, 38 };
    const float n = static_cast<float>(terrain.aquiferNoise(x, z));
    if (n < 0.12f)
        return kNoCaveWater;
    return levels[static_cast<std::size_t>(std::min(3, static_cast<int>((n - 0.12f) / 0.2f)))];
}

struct CaveWaterTable {
    static constexpr int kSide = ChunkSize + 2;
    std::array<int, kSide * kSide> level{};

    void build(const TerrainModel& terrain, int firstX, int firstZ)
    {
        for (int j = 0; j < kSide; ++j)
            for (int i = 0; i < kSide; ++i)
                level[static_cast<std::size_t>(j * kSide + i)] = caveWaterLevel(terrain, firstX + i - 1, firstZ + j - 1);
    }
    int at(int localX, int localZ) const { return level[static_cast<std::size_t>((localZ + 1) * kSide + localX + 1)]; }
};

BlockId caveFluid(const CaveWaterTable& table, int localX, int y, int localZ)
{
    if (y < kLavaLevel)
        return Blocks::Lava;
    const int own = table.at(localX, localZ);
    if (y >= own)
        return Air;
    const int lowest = std::min(
        { own, table.at(localX - 1, localZ), table.at(localX + 1, localZ), table.at(localX, localZ - 1), table.at(localX, localZ + 1) });
    return y < lowest ? Blocks::Water : Blocks::Stone;
}

struct ColumnWork {
    std::array<Corner, kCorners * kCorners> corners;
    Corner& corner(int i, int j) { return corners[static_cast<std::size_t>(j * kCorners + i)]; }
};

void fillTerrain(const OverworldConfig& config,
                 const TerrainModel& terrain,
                 ColumnBuffer& buffer,
                 std::array<int, ChunkSize * ChunkSize>& tops,
                 WorldGenerationStats& stats)
{
    static thread_local ColumnWork work;
    static thread_local CaveWaterTable waterTable;
    const int firstX = buffer.firstX();
    const int firstZ = buffer.firstZ();
    waterTable.build(terrain, firstX, firstZ);

    for (int j = 0; j < kCorners; ++j) {
        for (int i = 0; i < kCorners; ++i) {
            Corner& corner = work.corner(i, j);
            corner.x = firstX + i * kDensityCell;
            corner.z = firstZ + j * kDensityCell;
            corner.shape = terrain.shape(corner.x, corner.z);
            corner.ceilLevel = std::min(floorDiv(TerrainModel::ceilingOf(corner.shape), kDensityCell) + 1, kTerrainTopY / kDensityCell + 1);
            const bool inland = corner.shape.height > static_cast<float>(config.seaLevel + 3);
            corner.open = inland ? smooth(static_cast<float>(terrain.entranceNoise(corner.x, corner.z)), 0.35f, 0.65f) : 0.0f;
        }
    }
    for (int j = 0; j < kCorners; ++j) {
        for (int i = 0; i < kCorners; ++i) {
            int level = work.corner(i, j).ceilLevel;
            for (int dj = -1; dj <= 1; ++dj)
                for (int di = -1; di <= 1; ++di)
                    if (i + di >= 0 && i + di < kCorners && j + dj >= 0 && j + dj < kCorners)
                        level = std::max(level, work.corner(i + di, j + dj).ceilLevel);
            Corner& corner = work.corner(i, j);
            corner.needLevel = level;
            for (int k = kLowestLevel; k <= level; ++k) {
                at(corner.density, k) = terrain.density(corner.shape, corner.x, k * kDensityCell, corner.z);
                at(corner.cave, k) = config.generateCaves ? caveMargin(terrain, corner, k * kDensityCell) : -1.0f;
            }
        }
    }

    tops.fill(WorldMinY - 1);
    for (int lz = 0; lz < ChunkSize; ++lz) {
        for (int lx = 0; lx < ChunkSize; ++lx) {
            const int cellX = lx / kDensityCell;
            const int cellZ = lz / kDensityCell;
            const float fx = static_cast<float>(lx % kDensityCell) / static_cast<float>(kDensityCell);
            const float fz = static_cast<float>(lz % kDensityCell) / static_cast<float>(kDensityCell);
            const std::array<const Corner*, 4> c{ &work.corner(cellX, cellZ), &work.corner(cellX + 1, cellZ),
                                                  &work.corner(cellX, cellZ + 1), &work.corner(cellX + 1, cellZ + 1) };
            const std::array<float, 4> weight{ (1.0f - fx) * (1.0f - fz), fx * (1.0f - fz), (1.0f - fx) * fz, fx * fz };
            int topLevel = 0;
            for (const Corner* corner : c)
                topLevel = std::max(topLevel, corner->ceilLevel);

            const auto blend = [&](int level, bool caves) {
                float sum = 0.0f;
                for (std::size_t n = 0; n < 4; ++n)
                    sum += weight[n] * at(caves ? c[n]->cave : c[n]->density, level);
                return sum;
            };

            const int x = firstX + lx;
            const int z = firstZ + lz;
            float upperDensity = blend(topLevel, false);
            float upperCave = blend(topLevel, true);
            int& top = tops[static_cast<std::size_t>(lz * ChunkSize + lx)];
            for (int level = topLevel - 1; level >= kLowestLevel; --level) {
                const float lowerDensity = blend(level, false);
                const float lowerCave = blend(level, true);
                for (int step = kDensityCell - 1; step >= 0; --step) {
                    const int y = level * kDensityCell + step;
                    if (y > kColumnTopY)
                        continue;
                    const float t = static_cast<float>(step) / static_cast<float>(kDensityCell);
                    if (mix(lowerDensity, upperDensity, t) <= 0.0f)
                        continue;
                    top = std::max(top, y);
                    if (mix(lowerCave, upperCave, t) > 0.0f) {
                        buffer.set(x, y, z, caveFluid(waterTable, lx, y, lz));
                        ++stats.caveBlocks;
                    } else {
                        buffer.set(x, y, z, Blocks::Stone);
                    }
                }
                upperDensity = lowerDensity;
                upperCave = lowerCave;
            }
        }
    }
}

BlockId layerAt(const TerrainModel& terrain, const ColumnInfo& info, int x, int y, int z, int depth)
{
    if (depth == 0)
        return info.topBlock;
    if (depth <= info.fillerDepth)
        return info.fillerBlock;
    if (info.banded)
        return depth <= info.fillerDepth + info.baseDepth ? badlandsBand(terrain, x, y, z) : BlockId{ 0 };
    if (depth <= info.fillerDepth + info.baseDepth)
        return info.baseBlock;
    return 0;
}
}

const TerrainModel& terrainModel(const OverworldConfig& config)
{
    struct Cached {
        std::uint32_t seed = 0;
        int sea = 0;
        std::unique_ptr<TerrainModel> model;
    };
    static thread_local Cached cache;
    if (!cache.model || cache.seed != config.seed || cache.sea != config.seaLevel) {
        cache.model = std::make_unique<TerrainModel>(config.seed, config.seaLevel);
        cache.seed = config.seed;
        cache.sea = config.seaLevel;
    }
    return *cache.model;
}

SurfaceSample sampleSurface(const OverworldConfig& config, int x, int z)
{
    const TerrainModel& terrain = terrainModel(config);
    const ColumnInfo info = describeColumn(terrain, x, z);
    if (info.flooded && info.iceCap)
        return { config.seaLevel - 1, Blocks::Ice, false, info.biome };
    return { info.top, info.topBlock, info.flooded, info.biome };
}

void removeFloatingStone(ColumnBuffer& buffer, std::array<int, ChunkSize * ChunkSize>& tops)
{
    constexpr int kBaseY = 24;
    int highest = kBaseY;
    for (const int top : tops)
        highest = std::max(highest, top);
    const int height = highest - kBaseY + 1;
    if (height < 2)
        return;

    static thread_local std::vector<std::uint8_t> state;
    static thread_local std::vector<std::uint32_t> stack;
    constexpr std::size_t kLayer = static_cast<std::size_t>(ChunkSize) * ChunkSize;
    state.assign(static_cast<std::size_t>(height) * kLayer, 0);
    stack.clear();

    const int firstX = buffer.firstX();
    const int firstZ = buffer.firstZ();
    bool anyBottomFace = false;
    for (int y = 0; y < height; ++y) {
        for (int z = 0; z < ChunkSize; ++z) {
            for (int x = 0; x < ChunkSize; ++x) {
                const std::size_t i = static_cast<std::size_t>(y) * kLayer + static_cast<std::size_t>(z * ChunkSize + x);
                const BlockId block = buffer.get(firstX + x, kBaseY + y, firstZ + z);
                if (block == Air || block == Blocks::Water || block == Blocks::Lava)
                    continue;
                state[i] = 1;
                const bool held = y == 0 || x == 0 || z == 0 || x == ChunkSize - 1 || z == ChunkSize - 1;
                if (held) {
                    state[i] = 2;
                    stack.push_back(static_cast<std::uint32_t>(i));
                } else if (state[i - kLayer] == 0) {
                    anyBottomFace = true;
                }
            }
        }
    }
    if (!anyBottomFace)
        return;

    while (!stack.empty()) {
        const std::uint32_t i = stack.back();
        stack.pop_back();
        const int y = static_cast<int>(i / kLayer);
        const int x = static_cast<int>(i % ChunkSize);
        const int z = static_cast<int>((i / ChunkSize) % ChunkSize);
        const auto hold = [&](std::uint32_t next) {
            if (state[next] == 1) {
                state[next] = 2;
                stack.push_back(next);
            }
        };
        if (x > 0)
            hold(i - 1);
        if (x < ChunkSize - 1)
            hold(i + 1);
        if (z > 0)
            hold(i - ChunkSize);
        if (z < ChunkSize - 1)
            hold(i + ChunkSize);
        if (y > 0)
            hold(i - static_cast<std::uint32_t>(kLayer));
        if (y < height - 1)
            hold(i + static_cast<std::uint32_t>(kLayer));
    }

    for (int y = 0; y < height; ++y) {
        for (int z = 0; z < ChunkSize; ++z) {
            for (int x = 0; x < ChunkSize; ++x) {
                if (state[static_cast<std::size_t>(y) * kLayer + static_cast<std::size_t>(z * ChunkSize + x)] == 1)
                    buffer.set(firstX + x, kBaseY + y, firstZ + z, Air);
            }
        }
    }
    for (int z = 0; z < ChunkSize; ++z) {
        for (int x = 0; x < ChunkSize; ++x) {
            int& top = tops[static_cast<std::size_t>(z * ChunkSize + x)];
            while (top >= kBaseY && buffer.get(firstX + x, top, firstZ + z) == Air)
                --top;
        }
    }
}

WorldGenerationStats generateColumn(VoxelWorld& world, const OverworldConfig& config, int chunkX, int chunkZ)
{
    WorldGenerationStats stats{};
    if (world.findChunk({ chunkX, WorldMinChunkY, chunkZ }))
        return stats;

    const TerrainModel& terrain = terrainModel(config);
    const int firstX = chunkX * ChunkSize;
    const int firstZ = chunkZ * ChunkSize;
    ColumnBuffer buffer(firstX, firstZ);

    std::array<int, ChunkSize * ChunkSize> tops{};
    fillTerrain(config, terrain, buffer, tops, stats);
    removeFloatingStone(buffer, tops);

    const int sea = config.seaLevel;
    std::vector<ColumnInfo> infos(static_cast<std::size_t>(ChunkSize * ChunkSize));
    for (int lz = 0; lz < ChunkSize; ++lz) {
        for (int lx = 0; lx < ChunkSize; ++lx) {
            const int x = firstX + lx;
            const int z = firstZ + lz;
            const int top = tops[static_cast<std::size_t>(lz * ChunkSize + lx)];
            if (top >= WorldMinY) {
                for (int y = top + 1; y < sea; ++y)
                    buffer.set(x, y, z, Blocks::Water);

                const ColumnInfo info = describeColumn(terrain, x, z, top);
                infos[static_cast<std::size_t>(lz * ChunkSize + lx)] = info;
                if (info.flooded && info.iceCap && top + 1 < sea)
                    buffer.set(x, sea - 1, z, Blocks::Ice);

                int surface = top;
                while (surface > WorldMinY && surface > top - 6 && buffer.get(x, surface, z) != Blocks::Stone)
                    --surface;
                if (buffer.get(x, surface, z) == Blocks::Stone) {
                    for (int depth = 0; surface - depth >= WorldMinY; ++depth) {
                        const int y = surface - depth;
                        if (buffer.get(x, y, z) != Blocks::Stone)
                            break;
                        const BlockId layer = layerAt(terrain, info, x, y, z, depth);
                        if (layer == 0)
                            break;
                        buffer.set(x, y, z, layer);
                    }
                }
            }

            for (int y = WorldMinY; y < 8; ++y) {
                const BlockId block = buffer.get(x, y, z);
                if (block == Blocks::Stone) {
                    const bool deep = y < 0 || unitFloat(hashCoords(config.seed ^ 0xdee95u, x, y, z)) < static_cast<float>(8 - y) / 8.0f;
                    if (deep)
                        buffer.set(x, y, z, Blocks::Deepslate);
                }
            }
            buffer.set(x, WorldMinY, z, Blocks::Bedrock);
            for (int y = WorldMinY + 1; y <= WorldMinY + 4; ++y)
                if (unitFloat(hashCoords(config.seed ^ 0xbed40cu, x, y, z)) < static_cast<float>(WorldMinY + 5 - y) / 5.0f)
                    buffer.set(x, y, z, Blocks::Bedrock);
        }
    }

    FeatureStats features;
    if (config.generateOres)
        placeOres(buffer, config, features);
    if (config.generatePonds)
        placePonds(buffer, terrain, tops, config.generatePlants, features);
    if (config.generateTrees)
        placeTrees(buffer, config, terrain, features);
    if (config.generateRocks)
        placeRocks(buffer, config, terrain, features);
    if (config.generatePlants)
        placeGroundCover(buffer, config, terrain, tops, infos, features);
    if (config.generateVillages)
        placeVillage(buffer, terrain, config.generatePlants, features);
    if (config.waystones)
        stats.waystones += placeWaystones(buffer, config, terrain);
    stats.plantsCreated += features.plants;
    stats.rockBlocks += features.rockBlocks;
    stats.treesCreated += features.trees;
    stats.oreBlocks += features.oreBlocks;
    stats.villagePieces += features.villagePieces;

    const int topSection = floorDiv(buffer.highestBlock(), ChunkSize);
    for (int sectionY = WorldMinChunkY; sectionY <= topSection; ++sectionY) {
        VoxelChunk chunk;
        chunk.assignBlocks(buffer.section(sectionY));
        if (world.insertChunk({ chunkX, sectionY, chunkZ }, std::move(chunk))) {
            ++stats.chunksCreated;
            stats.blocksWritten += world.findChunk({ chunkX, sectionY, chunkZ })->nonAirCount();
        }
    }
    return stats;
}

namespace {
constexpr int kWoodedSpawnRings = 110;
constexpr int kSpawnRings = 160;

bool isWooded(Biome biome) noexcept
{
    return biome == Biome::Forest || biome == Biome::BirchForest || biome == Biome::DarkForest || biome == Biome::Taiga ||
           biome == Biome::CherryGrove;
}

bool hasWoodNearby(const TerrainModel& terrain, int x, int z, Biome here)
{
    if (isWooded(here))
        return true;
    if (here != Biome::Plains && here != Biome::Meadow && here != Biome::Savanna)
        return false;
    constexpr int kWalk = 40;
    for (int dz = -kWalk; dz <= kWalk; dz += kWalk)
        for (int dx = -kWalk; dx <= kWalk; dx += kWalk)
            if (isWooded(describeColumn(terrain, x + dx, z + dz, terrain.topSolid(x + dx, z + dz)).biome))
                return true;
    return false;
}

std::optional<SpawnSite> searchSpawnSite(const OverworldConfig& config, int rings, bool wooded)
{
    const TerrainModel& terrain = terrainModel(config);
    const int sea = config.seaLevel;
    for (int ring = 0; ring <= rings; ++ring) {
        for (int j = -ring; j <= ring; ++j) {
            for (int i = -ring; i <= ring; ++i) {
                if (std::max(std::abs(i), std::abs(j)) != ring)
                    continue;
                const int x = i * 16 + 8;
                const int z = j * 16 + 8;
                const int top = terrain.topSolid(x, z);
                if (top < sea + 2 || top > sea + 28)
                    continue;
                const ColumnInfo info = describeColumn(terrain, x, z, top);
                switch (info.biome) {
                    case Biome::Beach:
                    case Biome::SnowyBeach:
                    case Biome::StonyShore:
                    case Biome::River:
                    case Biome::FrozenRiver:
                    case Biome::Swamp:
                    case Biome::IceSpikes:
                    case Biome::Badlands:
                    case Biome::JaggedPeaks:
                    case Biome::FrozenPeaks:
                    case Biome::StonyPeaks:
                    case Biome::SnowySlopes:
                    case Biome::Jungle:
                        continue;
                    default:
                        break;
                }
                if (terrain.entranceNoise(x, z) > 0.25 || (config.generateVillages && insideVillage(terrain, x, z, kVillageSpawnMargin)) ||
                    (config.generatePonds && nearPond(terrain, x, z, kPondSpawnMargin)))
                    continue;
                bool suitable = true;
                for (int dz = -12; dz <= 12 && suitable; dz += 6) {
                    for (int dx = -12; dx <= 12 && suitable; dx += 6) {
                        const int nearby = terrain.topSolid(x + dx, z + dz);
                        suitable = nearby >= sea + 1 && std::abs(nearby - top) <= (std::abs(dx) <= 6 && std::abs(dz) <= 6 ? 3 : 5);
                    }
                }
                if (suitable && (!wooded || hasWoodNearby(terrain, x, z, info.biome)))
                    return SpawnSite{ x, z };
            }
        }
    }
    return std::nullopt;
}
}

SpawnSite findSpawnSite(const OverworldConfig& config)
{
    std::optional<SpawnSite> site;
    if (config.woodedSpawn)
        site = searchSpawnSite(config, kWoodedSpawnRings, true);
    if (!site)
        site = searchSpawnSite(config, kSpawnRings, false);
    return site.value_or(SpawnSite{});
}
}
