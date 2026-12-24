#include "Ponds.hpp"

#include "Random.hpp"
#include "Village.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace Engine::Voxel {
namespace {
constexpr float kRimEdge = 1.38f;

float pondChance(Biome biome) noexcept
{
    switch (biome) {
        case Biome::Swamp:
            return 1.0f;
        case Biome::Jungle:
            return 0.7f;
        case Biome::Plains:
        case Biome::Meadow:
        case Biome::Forest:
        case Biome::BirchForest:
        case Biome::DarkForest:
        case Biome::CherryGrove:
            return 0.5f;
        case Biome::Taiga:
        case Biome::SnowyTaiga:
        case Biome::SnowyPlains:
            return 0.4f;
        case Biome::Savanna:
            return 0.25f;
        default:
            return 0.0f;
    }
}

bool frozen(Biome biome) noexcept
{
    return biome == Biome::SnowyTaiga || biome == Biome::SnowyPlains;
}

Pond computePond(const TerrainModel& terrain, int cellX, int cellZ)
{
    Pond pond;
    const std::uint32_t hash = hashCoords(terrain.seed() ^ 0x90d5a1u, cellX, 41, cellZ);
    if (unitFloat(hash) > 0.5f)
        return pond;
    const int centerX = cellX * kPondCell + 10 + static_cast<int>((hash >> 8) % 20u);
    const int centerZ = cellZ * kPondCell + 10 + static_cast<int>((hash >> 16) % 20u);
    const int radiusX = 3 + static_cast<int>((hash >> 4) & 3u);
    const int radiusZ = 3 + static_cast<int>((hash >> 6) & 3u);

    const int sea = terrain.seaLevel();
    const int top = terrain.topSolid(centerX, centerZ);
    if (top < sea + 3 || top > sea + 60)
        return pond;
    const ColumnInfo info = describeColumn(terrain, centerX, centerZ, top);
    const float chance = pondChance(info.biome);
    if (chance <= 0.0f || info.flooded || info.slope > 0.7f)
        return pond;
    if (unitFloat(mixBits(hash ^ 0x2f6e9a3du)) > chance)
        return pond;

    int waterY = top;
    constexpr int kRingSamples = 12;
    for (int i = 0; i < kRingSamples; ++i) {
        const float angle = static_cast<float>(i) * (2.0f * std::numbers::pi_v<float> / static_cast<float>(kRingSamples));
        const int x = centerX + static_cast<int>(std::lround(std::cos(angle) * static_cast<float>(radiusX) * 1.4f));
        const int z = centerZ + static_cast<int>(std::lround(std::sin(angle) * static_cast<float>(radiusZ) * 1.4f));
        const int ring = terrain.topSolid(x, z);
        if (ring < sea + 2 || ring < top - 3 || ring > top + 4)
            return pond;
        waterY = std::min(waterY, ring);
    }
    if (waterY < sea + 1)
        return pond;
    if (insideVillage(terrain, centerX, centerZ, kPondReach + 12))
        return pond;

    pond.exists = true;
    pond.centerX = centerX;
    pond.centerZ = centerZ;
    pond.radiusX = radiusX;
    pond.radiusZ = radiusZ;
    pond.waterY = waterY;
    pond.biome = info.biome;
    pond.seed = hash;
    return pond;
}

struct CacheEntry {
    std::uint32_t seed = 0;
    int sea = 0;
    int cellX = 0;
    int cellZ = 0;
    bool filled = false;
    Pond pond;
};

BlockId bedBlock(Biome biome, float roll) noexcept
{
    if (biome == Biome::Swamp)
        return roll < 0.5f ? Blocks::Mud : Blocks::Clay;
    return roll < 0.35f ? Blocks::Clay : roll < 0.6f ? Blocks::Sand : roll < 0.75f ? Blocks::Gravel : Blocks::Dirt;
}

BlockId bankBlock(Biome biome, float roll, float r, BlockId original) noexcept
{
    if (r > 1.2f)
        return original;
    if (biome == Biome::Swamp)
        return roll < 0.4f ? Blocks::Mud : roll < 0.55f ? Blocks::Clay : original;
    return roll < 0.45f ? Blocks::Sand : roll < 0.65f ? Blocks::Clay : roll < 0.7f ? Blocks::Gravel : original;
}

void carve(ColumnBuffer& column, const Pond& pond, int x, int z, int& top, bool reeds, FeatureStats& stats)
{
    const float dx = static_cast<float>(x - pond.centerX) / (static_cast<float>(pond.radiusX) + 0.5f);
    const float dz = static_cast<float>(z - pond.centerZ) / (static_cast<float>(pond.radiusZ) + 0.5f);
    const float wobble = (unitFloat(hashCoords(pond.seed, x, 5, z)) - 0.5f) * 0.22f;
    const float r = std::sqrt(dx * dx + dz * dz) + wobble;
    if (r >= kRimEdge)
        return;
    const float roll = unitFloat(mixBits(hashCoords(pond.seed ^ 0x51b3u, x, 9, z)));

    if (r < 1.0f) {
        const int depth = r < 0.55f ? 2 : 1;
        const int bedY = pond.waterY - depth;
        for (int y = pond.waterY + 1; y <= top; ++y)
            column.set(x, y, z, Air);
        for (int y = top + 1; y < bedY; ++y)
            column.set(x, y, z, Blocks::Dirt);
        column.set(x, bedY, z, bedBlock(pond.biome, roll));
        for (int y = bedY + 1; y <= pond.waterY; ++y)
            column.set(x, y, z, Blocks::Water);
        if (frozen(pond.biome))
            column.set(x, pond.waterY, z, Blocks::Ice);
        stats.pondBlocks += static_cast<std::size_t>(depth);
        top = bedY;
        return;
    }

    for (int y = top + 1; y <= pond.waterY; ++y)
        column.set(x, y, z, Blocks::Dirt);
    top = std::max(top, pond.waterY);
    column.set(x, top, z, bankBlock(pond.biome, roll, r, column.get(x, top, z)));
    if (reeds && top == pond.waterY && roll > 0.8f && !frozen(pond.biome) && column.get(x, top + 1, z) == Air) {
        const int height = 1 + static_cast<int>((roll - 0.8f) * 15.0f);
        const BlockId base = column.get(x, top, z);
        if (base == Blocks::Sand || base == Blocks::Dirt || base == Blocks::Grass || base == Blocks::Clay || base == Blocks::Mud) {
            for (int i = 0; i < height && column.get(x, top + 1 + i, z) == Air; ++i) {
                column.set(x, top + 1 + i, z, Blocks::SugarCane);
                ++stats.plants;
            }
        }
    }
}
}

Pond pondInCell(const TerrainModel& terrain, int cellX, int cellZ)
{
    static thread_local std::array<CacheEntry, 48> cache;
    static thread_local std::size_t next = 0;
    for (const CacheEntry& entry : cache)
        if (entry.filled && entry.seed == terrain.seed() && entry.sea == terrain.seaLevel() && entry.cellX == cellX && entry.cellZ == cellZ)
            return entry.pond;
    const Pond pond = computePond(terrain, cellX, cellZ);
    cache[next] = { terrain.seed(), terrain.seaLevel(), cellX, cellZ, true, pond };
    next = (next + 1) % cache.size();
    return pond;
}

bool nearPond(const TerrainModel& terrain, int x, int z, int margin)
{
    const int reach = kPondReach + margin;
    for (int cellZ = floorDiv(z - reach, kPondCell); cellZ <= floorDiv(z + reach, kPondCell); ++cellZ) {
        for (int cellX = floorDiv(x - reach, kPondCell); cellX <= floorDiv(x + reach, kPondCell); ++cellX) {
            const Pond pond = pondInCell(terrain, cellX, cellZ);
            if (!pond.exists)
                continue;
            const float dx = static_cast<float>(x - pond.centerX) / (static_cast<float>(pond.radiusX) + 0.5f + static_cast<float>(margin));
            const float dz = static_cast<float>(z - pond.centerZ) / (static_cast<float>(pond.radiusZ) + 0.5f + static_cast<float>(margin));
            if (dx * dx + dz * dz < kRimEdge * kRimEdge + 0.35f)
                return true;
        }
    }
    return false;
}

void placePonds(ColumnBuffer& column, const TerrainModel& terrain, std::span<int> tops, bool reeds, FeatureStats& stats)
{
    const int reach = kPondReach;
    for (int cellZ = floorDiv(column.firstZ() - reach, kPondCell); cellZ <= floorDiv(column.firstZ() + ChunkSize - 1 + reach, kPondCell);
         ++cellZ) {
        for (int cellX = floorDiv(column.firstX() - reach, kPondCell);
             cellX <= floorDiv(column.firstX() + ChunkSize - 1 + reach, kPondCell); ++cellX) {
            const Pond pond = pondInCell(terrain, cellX, cellZ);
            if (!pond.exists)
                continue;
            for (int lz = 0; lz < ChunkSize; ++lz) {
                for (int lx = 0; lx < ChunkSize; ++lx) {
                    int& top = tops[static_cast<std::size_t>(lz * ChunkSize + lx)];
                    if (top < WorldMinY)
                        continue;
                    carve(column, pond, column.firstX() + lx, column.firstZ() + lz, top, reeds, stats);
                }
            }
        }
    }
}
}
