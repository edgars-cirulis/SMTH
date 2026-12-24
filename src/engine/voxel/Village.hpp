#pragma once

#include "ColumnBuffer.hpp"
#include "Features.hpp"
#include "Terrain.hpp"

#include <cstdint>
#include <memory>
#include <vector>

namespace Engine::Voxel {
inline constexpr int kVillageRegion = 192;
inline constexpr int kVillageMaxReach = 44;
inline constexpr int kVillageClearMargin = 9;
inline constexpr int kVillageSpawnMargin = 44;

enum class VillageStyle : std::uint8_t {
    Timber,
    Spruce,
    Acacia,
    Sandstone,
};

enum class PieceKind : std::uint8_t {
    Cottage,
    House,
    TallHouse,
    Hall,
    Church,
    Garden,
    Stall,
    Well,
    Lamp,
};

struct VillageRect {
    int minX = 0;
    int minZ = 0;
    int maxX = -1;
    int maxZ = -1;

    bool empty() const noexcept { return maxX < minX || maxZ < minZ; }
    bool contains(int x, int z) const noexcept { return x >= minX && x <= maxX && z >= minZ && z <= maxZ; }
    bool overlaps(const VillageRect& other) const noexcept
    {
        return !empty() && !other.empty() && minX <= other.maxX && maxX >= other.minX && minZ <= other.maxZ && maxZ >= other.minZ;
    }
    VillageRect grown(int amount) const noexcept { return { minX - amount, minZ - amount, maxX + amount, maxZ + amount }; }
};

struct VillagePiece {
    PieceKind kind = PieceKind::Cottage;
    std::uint8_t facing = 0;
    int anchorX = 0;
    int anchorZ = 0;
    int groundY = 0;
    int width = 1;
    int depth = 1;
    std::uint8_t roofFamily = 21;
    std::uint32_t seed = 0;
    VillageRect footprint;
};

struct VillagePlan {
    bool exists = false;
    VillageStyle style = VillageStyle::Timber;
    int centerX = 0;
    int centerZ = 0;
    int groundY = 0;
    std::uint32_t seed = 0;
    VillageRect claim;
    VillageRect plaza;
    std::vector<VillageRect> roads;
    std::vector<VillagePiece> pieces;
};

std::shared_ptr<const VillagePlan> villagePlan(const TerrainModel& terrain, int regionX, int regionZ);

constexpr int villageRegionOf(int coordinate) noexcept
{
    return floorDiv(coordinate + kVillageRegion / 2, kVillageRegion);
}

bool insideVillage(const TerrainModel& terrain, int x, int z, int margin);

void placeVillage(ColumnBuffer& column, const TerrainModel& terrain, bool plants, FeatureStats& stats);
}
