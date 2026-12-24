#include "Waystones.hpp"

#include "Noise.hpp"
#include "Ponds.hpp"
#include "Village.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>

namespace Engine::Voxel {
namespace {
constexpr int kTries = 14;
constexpr int kRegionMargin = 28;
constexpr int kSteepest = 3;
constexpr int kNearest = 34;
constexpr int kFarthest = 62;
constexpr int kStones = 7;

WaystoneSite siteAt(const OverworldConfig& config, int x, int z, int groundY)
{
    return { x, z, groundY, hashCoords(config.seed ^ 0x3a7f11u, x, 5, z) };
}

std::optional<WaystoneSite> levelGround(const OverworldConfig& config, const TerrainModel& terrain, int x, int z)
{
    const int middle = terrain.topSolid(x, z);
    if (middle < terrain.seaLevel() + 1 || middle > 150)
        return std::nullopt;
    int highest = middle;
    int lowest = middle;
    for (const auto& [dx, dz] :
         std::array<std::array<int, 2>, 8>{ { { -5, 0 }, { 5, 0 }, { 0, -5 }, { 0, 5 }, { -4, -4 }, { 4, -4 }, { -4, 4 }, { 4, 4 } } }) {
        const int top = terrain.topSolid(x + dx, z + dz);
        highest = std::max(highest, top);
        lowest = std::min(lowest, top);
    }
    if (highest - lowest > kSteepest || lowest < terrain.seaLevel())
        return std::nullopt;
    if (terrain.entranceNoise(x, z) > 0.25 || (config.generateVillages && insideVillage(terrain, x, z, kWaystoneReach + 8)) ||
        (config.generatePonds && nearPond(terrain, x, z, kWaystoneReach + 6)))
        return std::nullopt;
    for (const TreeClearing& area : config.treeClearings)
        if (x >= area.minX - 9 && x <= area.maxX + 9 && z >= area.minZ - 9 && z <= area.maxZ + 9)
            return std::nullopt;
    return siteAt(config, x, z, middle);
}

std::optional<WaystoneSite> search(const OverworldConfig& config, const TerrainModel& terrain, int regionX, int regionZ)
{
    for (int attempt = 0; attempt < kTries; ++attempt) {
        const std::uint32_t roll = hashCoords(config.seed ^ 0x77a5c3u, regionX, attempt, regionZ);
        constexpr int kSpan = kWaystoneRegion - 2 * kRegionMargin;
        const int x = regionX * kWaystoneRegion + kRegionMargin + static_cast<int>(roll % kSpan);
        const int z = regionZ * kWaystoneRegion + kRegionMargin + static_cast<int>((roll >> 12) % kSpan);
        if (config.firstWaystone && std::max(std::abs(x - config.firstWaystone->x), std::abs(z - config.firstWaystone->z)) < 90)
            continue;
        if (const std::optional<WaystoneSite> site = levelGround(config, terrain, x, z))
            return site;
    }
    return std::nullopt;
}

bool touches(const WaystoneSite& site, const ColumnBuffer& column)
{
    return site.x + kWaystoneReach >= column.firstX() && site.x - kWaystoneReach < column.firstX() + ChunkSize &&
           site.z + kWaystoneReach >= column.firstZ() && site.z - kWaystoneReach < column.firstZ() + ChunkSize;
}

template <typename Visit>
void eachSite(const OverworldConfig& config, const TerrainModel& terrain, int minX, int minZ, int maxX, int maxZ, const Visit& visit)
{
    if (config.firstWaystone)
        visit(siteAt(config, config.firstWaystone->x, config.firstWaystone->z, config.firstWaystone->groundY));
    for (int regionZ = waystoneRegionOf(minZ); regionZ <= waystoneRegionOf(maxZ); ++regionZ)
        for (int regionX = waystoneRegionOf(minX); regionX <= waystoneRegionOf(maxX); ++regionX)
            if (const std::optional<WaystoneSite> site = waystoneIn(config, terrain, regionX, regionZ))
                visit(*site);
}

void build(ColumnBuffer& column, const WaystoneSite& site)
{
    const auto roll = [&site](int x, int y, int z) { return hashCoords(site.seed, x, y, z); };
    const int floor = site.groundY;
    for (int dz = -kWaystoneReach; dz <= kWaystoneReach; ++dz) {
        for (int dx = -kWaystoneReach; dx <= kWaystoneReach; ++dx) {
            const float away = std::hypot(static_cast<float>(dx), static_cast<float>(dz));
            const int x = site.x + dx;
            const int z = site.z + dz;
            if (away > 5.6f || !column.contains(x, floor, z))
                continue;
            for (int y = floor + 1; y <= floor + 7; ++y)
                column.set(x, y, z, Air);
            if (away > 4.7f) {
                if (column.get(x, floor, z) == Air)
                    column.set(x, floor, z, Blocks::Moss);
                continue;
            }
            for (int y = floor; y > floor - 6 && (y == floor || column.get(x, y, z) == Air); --y)
                column.set(x, y, z, Blocks::Cobblestone);
            const std::uint32_t pick = roll(dx, 0, dz) % 10u;
            const bool ring = away > 2.4f && away < 3.6f;
            column.set(x, floor, z,
                       ring ? (pick < 4u ? Blocks::Moss : Blocks::Grass)
                            : (pick < 3u ? Blocks::Moss : (pick < 6u ? Blocks::Cobblestone : Blocks::StoneBricks)));
        }
    }
    for (int stone = 0; stone < kStones; ++stone) {
        const float angle = 6.2831853f * (static_cast<float>(stone) + 0.35f) / static_cast<float>(kStones);
        const int x = site.x + static_cast<int>(std::lround(4.0f * std::cos(angle)));
        const int z = site.z + static_cast<int>(std::lround(4.0f * std::sin(angle)));
        const std::uint32_t pick = roll(stone, 9, 1);
        const int tall = 1 + static_cast<int>(pick % 4u);
        for (int y = 1; y <= tall; ++y)
            column.set(x, floor + y, z,
                       (pick >> (4 + y)) % 3u == 0u ? Blocks::Moss : (y == tall && tall > 2 ? Blocks::StoneBricks : Blocks::Stone));
    }
    column.set(site.x, floor + 1, site.z, Blocks::StoneBricks);
    column.set(site.x, floor + 2, site.z, Blocks::Deepslate);
    column.set(site.x, floor + 3, site.z, Blocks::Waystone);
    column.set(site.x, floor + 4, site.z, Blocks::Deepslate);
}
}

std::optional<WaystoneSite> waystoneNear(const OverworldConfig& config, const TerrainModel& terrain, int x, int z)
{
    for (int ring = kNearest; ring <= kFarthest; ring += 4) {
        for (int step = 0; step < 24; ++step) {
            const float angle = 6.2831853f * (static_cast<float>(step) / 24.0f + static_cast<float>(config.seed % 97u) / 97.0f);
            const int px = x + static_cast<int>(std::lround(static_cast<float>(ring) * std::cos(angle)));
            const int pz = z + static_cast<int>(std::lround(static_cast<float>(ring) * std::sin(angle)));
            if (const std::optional<WaystoneSite> site = levelGround(config, terrain, px, pz))
                return site;
        }
    }
    return std::nullopt;
}

std::optional<WaystoneSite> waystoneIn(const OverworldConfig& config, const TerrainModel& terrain, int regionX, int regionZ)
{
    struct Entry {
        std::uint32_t seed = 0;
        int sea = 0;
        int regionX = 0;
        int regionZ = 0;
        bool villages = false;
        std::optional<SitePoint> first;
        std::size_t clearings = 0;
        bool known = false;
        std::optional<WaystoneSite> site;
    };
    static thread_local std::array<Entry, 16> cache;
    static thread_local std::size_t next = 0;
    for (const Entry& entry : cache)
        if (entry.known && entry.seed == terrain.seed() && entry.sea == terrain.seaLevel() && entry.regionX == regionX &&
            entry.regionZ == regionZ && entry.villages == config.generateVillages && entry.first == config.firstWaystone &&
            entry.clearings == config.treeClearings.size())
            return entry.site;
    const std::optional<WaystoneSite> site = search(config, terrain, regionX, regionZ);
    cache[next] = { terrain.seed(),       terrain.seaLevel(),          regionX, regionZ, config.generateVillages,
                    config.firstWaystone, config.treeClearings.size(), true,    site };
    next = (next + 1) % cache.size();
    return site;
}

bool nearWaystone(const OverworldConfig& config, const TerrainModel& terrain, int x, int z, int margin)
{
    if (!config.waystones)
        return false;
    bool found = false;
    eachSite(config, terrain, x - margin, z - margin, x + margin, z + margin,
             [&](const WaystoneSite& site) { found |= std::abs(site.x - x) <= margin && std::abs(site.z - z) <= margin; });
    return found;
}

std::size_t placeWaystones(ColumnBuffer& column, const OverworldConfig& config, const TerrainModel& terrain)
{
    std::size_t placed = 0;
    eachSite(config, terrain, column.firstX() - kWaystoneReach, column.firstZ() - kWaystoneReach,
             column.firstX() + ChunkSize - 1 + kWaystoneReach, column.firstZ() + ChunkSize - 1 + kWaystoneReach,
             [&](const WaystoneSite& site) {
                 if (!touches(site, column))
                     return;
                 build(column, site);
                 ++placed;
             });
    return placed;
}
}
