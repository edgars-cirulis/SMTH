#include "Village.hpp"

#include "Biomes.hpp"
#include "BlockShapes.hpp"
#include "Random.hpp"
#include "VillageBuilders.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>

namespace Engine::Voxel {
namespace {
constexpr int kPlazaRadius = 5;
constexpr int kRoadStart = kPlazaRadius;
constexpr int kStreetGap = 3;
constexpr int kMinPieces = 6;

constexpr int kBrownRoof = 23;
constexpr int kClayRoof = 22;
constexpr int kSlateRoof = 21;
constexpr int kSpruceRoof = 2;
constexpr int kAcaciaRoof = 6;
constexpr int kTerracottaRoof = 19;
constexpr int kSandstoneRoof = 14;

constexpr BlockId kCutSandstone = detail::idOfName("cut_sandstone");
constexpr BlockId kSmoothSandstone = detail::idOfName("smooth_sandstone");
constexpr BlockId kStoneBricks = detail::idOfName("stone_bricks");
constexpr BlockId kMossyCobble = detail::idOfName("mossy_cobblestone");

bool villageBiome(Biome biome) noexcept
{
    switch (biome) {
        case Biome::Plains:
        case Biome::Meadow:
        case Biome::Forest:
        case Biome::BirchForest:
        case Biome::CherryGrove:
        case Biome::Taiga:
        case Biome::SnowyTaiga:
        case Biome::SnowyPlains:
        case Biome::Savanna:
        case Biome::Desert:
            return true;
        default:
            return false;
    }
}

VillageStyle styleOf(Biome biome) noexcept
{
    switch (biome) {
        case Biome::Taiga:
        case Biome::SnowyTaiga:
        case Biome::SnowyPlains:
            return VillageStyle::Spruce;
        case Biome::Savanna:
            return VillageStyle::Acacia;
        case Biome::Desert:
            return VillageStyle::Sandstone;
        default:
            return VillageStyle::Timber;
    }
}

int roofFor(VillageStyle style, Random& random) noexcept
{
    switch (style) {
        case VillageStyle::Spruce:
            return random.chance(0.6f) ? kSpruceRoof : kSlateRoof;
        case VillageStyle::Acacia:
            return random.chance(0.6f) ? kAcaciaRoof : kTerracottaRoof;
        case VillageStyle::Sandstone:
            return kSandstoneRoof;
        default: {
            const std::array<int, 3> options{ kBrownRoof, kClayRoof, kSlateRoof };
            return options[random.next() % options.size()];
        }
    }
}

struct Sample {
    int top = 0;
    Biome biome = Biome::Plains;
    bool usable = false;
};

Sample sampleAt(const TerrainModel& terrain, int x, int z)
{
    Sample sample;
    sample.top = terrain.topSolid(x, z);
    if (sample.top < terrain.seaLevel() + 1)
        return sample;
    const ColumnInfo info = describeColumn(terrain, x, z, sample.top);
    sample.biome = info.biome;
    sample.usable = !info.flooded && villageBiome(info.biome);
    return sample;
}

int marchArm(const TerrainModel& terrain, int centerX, int centerZ, int direction, int limit)
{
    const int sea = terrain.seaLevel();
    int previous = terrain.topSolid(centerX + kFacingX[direction] * kRoadStart, centerZ + kFacingZ[direction] * kRoadStart);
    int last = 0;
    for (int t = kRoadStart + 1; t <= limit; t += 2) {
        const int x = centerX + kFacingX[direction] * t;
        const int z = centerZ + kFacingZ[direction] * t;
        const int top = terrain.topSolid(x, z);
        if (top < sea + 1 || std::abs(top - previous) > 2)
            break;
        if (t % 6 == 0 && !sampleAt(terrain, x, z).usable)
            break;
        previous = top;
        last = t;
    }
    return last >= 12 ? last : 0;
}

VillageRect armRect(int centerX, int centerZ, int direction, int from, int to)
{
    const int x0 = centerX + kFacingX[direction] * from;
    const int x1 = centerX + kFacingX[direction] * to;
    const int z0 = centerZ + kFacingZ[direction] * from;
    const int z1 = centerZ + kFacingZ[direction] * to;
    const int spreadX = kFacingX[direction] == 0 ? 1 : 0;
    const int spreadZ = kFacingZ[direction] == 0 ? 1 : 0;
    return { std::min(x0, x1) - spreadX, std::min(z0, z1) - spreadZ, std::max(x0, x1) + spreadX, std::max(z0, z1) + spreadZ };
}

struct Candidate {
    PieceKind kind = PieceKind::Cottage;
    int along = 5;
    int away = 5;
};

Candidate pickCandidate(Random& random, int& halls)
{
    const float roll = random.unit();
    if (roll < 0.28f)
        return { PieceKind::Cottage, 5, 5 };
    if (roll < 0.55f)
        return { PieceKind::House, random.range(6, 7), random.range(5, 7) };
    if (roll < 0.68f)
        return { PieceKind::TallHouse, 7, 7 };
    if (roll < 0.76f && halls < 2) {
        ++halls;
        return { PieceKind::Hall, 9, 7 };
    }
    if (roll < 0.93f)
        return { PieceKind::Garden, 7, 7 };
    return { PieceKind::Stall, 3, 3 };
}

struct Placement {
    int anchorX = 0;
    int anchorZ = 0;
    VillageRect footprint;
    int porchX = 0;
    int porchZ = 0;
};

Placement placementFor(int centerX, int centerZ, int direction, std::uint8_t facing, int offset, int along, int away, int side)
{
    const std::uint8_t awayDir = static_cast<std::uint8_t>((direction + (side == 0 ? 1 : 3)) & 3);
    const int ax = kFacingX[direction];
    const int az = kFacingZ[direction];
    const int px = kFacingX[awayDir];
    const int pz = kFacingZ[awayDir];
    const int x0 = centerX + ax * offset + px * kStreetGap;
    const int z0 = centerZ + az * offset + pz * kStreetGap;
    const int x1 = centerX + ax * (offset + along - 1) + px * (kStreetGap + away - 1);
    const int z1 = centerZ + az * (offset + along - 1) + pz * (kStreetGap + away - 1);

    Placement placement;
    placement.footprint = { std::min(x0, x1), std::min(z0, z1), std::max(x0, x1), std::max(z0, z1) };
    const int rightX = kFacingX[(facing + 1) & 3];
    const int rightZ = kFacingZ[(facing + 1) & 3];
    const int frontX = kFacingX[facing];
    const int frontZ = kFacingZ[facing];
    const VillageRect& f = placement.footprint;
    placement.anchorX = rightX > 0 ? f.minX : rightX < 0 ? f.maxX : frontX > 0 ? f.maxX : f.minX;
    placement.anchorZ = rightZ > 0 ? f.minZ : rightZ < 0 ? f.maxZ : frontZ > 0 ? f.maxZ : f.minZ;
    const int doorU = (along - 1) / 2;
    placement.porchX = placement.anchorX + doorU * rightX + frontX;
    placement.porchZ = placement.anchorZ + doorU * rightZ + frontZ;
    return placement;
}

bool groundFits(const TerrainModel& terrain, const Placement& placement, int& groundY)
{
    const int sea = terrain.seaLevel();
    groundY = terrain.topSolid(placement.porchX, placement.porchZ);
    if (groundY < sea + 1)
        return false;
    const VillageRect& f = placement.footprint;
    const int columns = f.maxX - f.minX > 7 ? 4 : 3;
    const int rows = f.maxZ - f.minZ > 7 ? 4 : 3;
    for (int j = 0; j < rows; ++j) {
        for (int i = 0; i < columns; ++i) {
            const int x = f.minX + (f.maxX - f.minX) * i / (columns - 1);
            const int z = f.minZ + (f.maxZ - f.minZ) * j / (rows - 1);
            const int top = terrain.topSolid(x, z);
            if (top < sea + 1 || std::abs(top - groundY) > 3)
                return false;
        }
    }
    return sampleAt(terrain, (f.minX + f.maxX) / 2, (f.minZ + f.maxZ) / 2).usable;
}

bool blocked(const VillagePlan& plan, const VillageRect& zone)
{
    if (zone.overlaps(plan.plaza.grown(1)))
        return true;
    for (const VillageRect& road : plan.roads)
        if (zone.overlaps(road))
            return true;
    for (const VillagePiece& piece : plan.pieces)
        if (piece.kind != PieceKind::Lamp && zone.overlaps(piece.footprint.grown(1)))
            return true;
    return false;
}

bool layoutVillage(const TerrainModel& terrain, Random& random, int centerX, int centerZ, VillagePlan& plan)
{
    const int sea = terrain.seaLevel();
    const Sample center = sampleAt(terrain, centerX, centerZ);
    if (!center.usable || center.top > sea + 70)
        return false;
    int low = center.top;
    int high = center.top;
    for (int dz = -8; dz <= 8; dz += 4) {
        for (int dx = -8; dx <= 8; dx += 4) {
            const int top = terrain.topSolid(centerX + dx, centerZ + dz);
            if (top < sea + 1)
                return false;
            low = std::min(low, top);
            high = std::max(high, top);
        }
    }
    if (high - low > 4)
        return false;

    plan = VillagePlan{};
    plan.style = styleOf(center.biome);
    plan.centerX = centerX;
    plan.centerZ = centerZ;
    plan.groundY = center.top;
    plan.seed = random.next();
    plan.plaza = { centerX - kPlazaRadius, centerZ - kPlazaRadius, centerX + kPlazaRadius, centerZ + kPlazaRadius };
    const std::uint8_t villageRoof = static_cast<std::uint8_t>(roofFor(plan.style, random));

    const bool mainAlongX = random.chance(0.5f);
    std::array<int, 4> length{};
    for (int direction = 0; direction < 4; ++direction) {
        const bool alongX = (direction & 1) == 1;
        const int limit = alongX == mainAlongX ? random.range(24, 34) : random.range(14, 24);
        length[static_cast<std::size_t>(direction)] = marchArm(terrain, centerX, centerZ, direction, limit);
    }
    if (length[0] + length[1] + length[2] + length[3] < 30)
        return false;
    for (int direction = 0; direction < 4; ++direction)
        if (length[static_cast<std::size_t>(direction)] > 0)
            plan.roads.push_back(armRect(centerX, centerZ, direction, kRoadStart, length[static_cast<std::size_t>(direction)]));

    VillagePiece well;
    well.kind = PieceKind::Well;
    well.anchorX = centerX - 1;
    well.anchorZ = centerZ - 1;
    well.groundY = center.top;
    well.width = 3;
    well.depth = 3;
    well.footprint = { centerX - 1, centerZ - 1, centerX + 1, centerZ + 1 };
    well.seed = random.next();
    well.roofFamily = villageRoof;
    plan.pieces.push_back(well);

    bool needChurch = true;
    int halls = 0;
    for (int direction = 0; direction < 4; ++direction) {
        const int armLength = length[static_cast<std::size_t>(direction)];
        for (int side = 0; side < 2; ++side) {
            const std::uint8_t awayDir = static_cast<std::uint8_t>((direction + (side == 0 ? 1 : 3)) & 3);
            const std::uint8_t facing = opposite(awayDir);
            const auto tryPlace = [&](const Candidate& candidate, int offset) {
                if (offset + candidate.along - 1 > armLength)
                    return false;
                const Placement placement =
                    placementFor(centerX, centerZ, direction, facing, offset, candidate.along, candidate.away, side);
                int groundY = 0;
                if (blocked(plan, placement.footprint.grown(1)) || !groundFits(terrain, placement, groundY))
                    return false;
                VillagePiece piece;
                piece.kind = candidate.kind;
                piece.facing = facing;
                piece.anchorX = placement.anchorX;
                piece.anchorZ = placement.anchorZ;
                piece.groundY = groundY;
                piece.width = candidate.along;
                piece.depth = candidate.away;
                piece.footprint = placement.footprint;
                piece.seed = random.next();
                piece.roofFamily = random.chance(0.8f) ? villageRoof : static_cast<std::uint8_t>(roofFor(plan.style, random));
                plan.pieces.push_back(piece);
                return true;
            };
            int offset = kRoadStart + 3;
            while (offset + 3 <= armLength) {
                const Candidate candidate = pickCandidate(random, halls);
                int advance = 3;
                if (needChurch && tryPlace({ PieceKind::Church, 7, 11 }, offset)) {
                    needChurch = false;
                    advance = 7 + random.range(2, 3);
                } else if (tryPlace(candidate, offset)) {
                    advance = candidate.along + random.range(2, 3);
                }
                offset += advance;
            }
        }
    }

    int buildings = 0;
    for (const VillagePiece& piece : plan.pieces)
        if (piece.kind != PieceKind::Well)
            ++buildings;
    if (buildings < kMinPieces)
        return false;

    const auto addLamp = [&](int x, int z) {
        const Sample sample = sampleAt(terrain, x, z);
        if (!sample.usable)
            return;
        for (const VillagePiece& piece : plan.pieces)
            if (piece.kind != PieceKind::Lamp && piece.footprint.grown(1).contains(x, z))
                return;
        VillagePiece lamp;
        lamp.kind = PieceKind::Lamp;
        lamp.anchorX = x;
        lamp.anchorZ = z;
        lamp.groundY = sample.top;
        lamp.footprint = { x, z, x, z };
        lamp.seed = random.next();
        plan.pieces.push_back(lamp);
    };
    for (const int dx : { -kPlazaRadius, kPlazaRadius })
        for (const int dz : { -kPlazaRadius, kPlazaRadius })
            addLamp(centerX + dx, centerZ + dz);
    for (int direction = 0; direction < 4; ++direction) {
        const int armLength = length[static_cast<std::size_t>(direction)];
        int side = direction & 1;
        for (int t = kRoadStart + 6; t <= armLength - 2; t += 11) {
            const std::uint8_t awayDir = static_cast<std::uint8_t>((direction + (side == 0 ? 1 : 3)) & 3);
            addLamp(centerX + kFacingX[direction] * t + kFacingX[awayDir] * 2, centerZ + kFacingZ[direction] * t + kFacingZ[awayDir] * 2);
            side ^= 1;
        }
    }

    VillageRect claim = plan.plaza;
    const auto extend = [&](const VillageRect& rect) {
        claim.minX = std::min(claim.minX, rect.minX);
        claim.minZ = std::min(claim.minZ, rect.minZ);
        claim.maxX = std::max(claim.maxX, rect.maxX);
        claim.maxZ = std::max(claim.maxZ, rect.maxZ);
    };
    for (const VillageRect& road : plan.roads)
        extend(road);
    for (const VillagePiece& piece : plan.pieces)
        extend(piece.footprint.grown(2));
    plan.claim = claim.grown(2);
    if (plan.claim.minX < centerX - kVillageMaxReach || plan.claim.maxX > centerX + kVillageMaxReach ||
        plan.claim.minZ < centerZ - kVillageMaxReach || plan.claim.maxZ > centerZ + kVillageMaxReach)
        return false;
    return true;
}

std::shared_ptr<const VillagePlan> buildRegion(const TerrainModel& terrain, int regionX, int regionZ)
{
    auto plan = std::make_shared<VillagePlan>();
    const std::uint32_t base = hashCoords(terrain.seed() ^ 0x7111a6eu, regionX, 11, regionZ);
    const bool home = regionX == 0 && regionZ == 0;
    Random gate(base);
    if (!home && gate.unit() > 0.6f)
        return plan;
    const int attempts = home ? 18 : 8;
    for (int attempt = 0; attempt < attempts; ++attempt) {
        Random random(mixBits(base + static_cast<std::uint32_t>(attempt + 1) * 0x9e3779b9u));
        const int spread = home ? std::min(40, 6 + attempt * 3) : 40;
        const int centerX = regionX * kVillageRegion + random.range(-spread, spread);
        const int centerZ = regionZ * kVillageRegion + random.range(-spread, spread);
        if (layoutVillage(terrain, random, centerX, centerZ, *plan)) {
            plan->exists = true;
            break;
        }
    }
    if (!plan->exists)
        *plan = VillagePlan{};
    return plan;
}

BlockId plazaBlock(VillageStyle style, float roll) noexcept
{
    if (style == VillageStyle::Sandstone)
        return roll < 0.4f ? kCutSandstone : roll < 0.75f ? Blocks::Sandstone : kSmoothSandstone;
    return roll < 0.4f ? kStoneBricks : roll < 0.7f ? Blocks::Cobblestone : roll < 0.85f ? kMossyCobble : Blocks::Gravel;
}

BlockId roadBlock(VillageStyle style, float roll) noexcept
{
    if (style == VillageStyle::Sandstone)
        return roll < 0.45f ? Blocks::Gravel : roll < 0.8f ? Blocks::Sandstone : Blocks::Sand;
    return roll < 0.34f ? Blocks::Gravel : roll < 0.7f ? Blocks::CoarseDirt : roll < 0.9f ? Blocks::Cobblestone : Blocks::Dirt;
}

void pave(ColumnBuffer& column, const VillagePlan& plan, int x, int z, bool plaza)
{
    int y = plan.groundY + 12;
    while (y >= plan.groundY - 14) {
        const BlockId id = column.get(x, y, z);
        if (id != Air && !isPlant(id))
            break;
        --y;
    }
    if (y < plan.groundY - 14)
        return;
    const BlockId surface = column.get(x, y, z);
    if (isWater(surface) || !blockDefinition(surface).solid)
        return;
    const float roll = unitFloat(hashCoords(plan.seed, x, 77, z));
    column.set(x, y, z, plaza ? plazaBlock(plan.style, roll) : roadBlock(plan.style, roll));
    for (int above = 1; above <= 4; ++above)
        if (isPlant(column.get(x, y + above, z)))
            column.set(x, y + above, z, Air);
}

std::ptrdiff_t countPlants(const ColumnBuffer& column) noexcept
{
    std::ptrdiff_t count = 0;
    for (int y = WorldMinY; y <= kColumnTopY; ++y)
        for (int z = column.firstZ(); z < column.firstZ() + ChunkSize; ++z)
            for (int x = column.firstX(); x < column.firstX() + ChunkSize; ++x)
                count += isPlant(column.get(x, y, z)) ? 1 : 0;
    return count;
}
}

std::shared_ptr<const VillagePlan> villagePlan(const TerrainModel& terrain, int regionX, int regionZ)
{
    struct Entry {
        std::uint32_t seed = 0;
        int sea = 0;
        int regionX = 0;
        int regionZ = 0;
        std::shared_ptr<const VillagePlan> plan;
    };
    static thread_local std::array<Entry, 16> cache;
    static thread_local std::size_t next = 0;
    for (const Entry& entry : cache)
        if (entry.plan && entry.seed == terrain.seed() && entry.sea == terrain.seaLevel() && entry.regionX == regionX &&
            entry.regionZ == regionZ)
            return entry.plan;
    std::shared_ptr<const VillagePlan> plan = buildRegion(terrain, regionX, regionZ);
    cache[next] = { terrain.seed(), terrain.seaLevel(), regionX, regionZ, plan };
    next = (next + 1) % cache.size();
    return plan;
}

bool insideVillage(const TerrainModel& terrain, int x, int z, int margin)
{
    for (int regionZ = villageRegionOf(z - margin); regionZ <= villageRegionOf(z + margin); ++regionZ) {
        for (int regionX = villageRegionOf(x - margin); regionX <= villageRegionOf(x + margin); ++regionX) {
            const std::shared_ptr<const VillagePlan> plan = villagePlan(terrain, regionX, regionZ);
            if (plan->exists && plan->claim.grown(margin).contains(x, z))
                return true;
        }
    }
    return false;
}

void placeVillage(ColumnBuffer& column, const TerrainModel& terrain, bool plants, FeatureStats& stats)
{
    const VillageRect area{ column.firstX(), column.firstZ(), column.firstX() + ChunkSize - 1, column.firstZ() + ChunkSize - 1 };
    std::ptrdiff_t plantsBefore = -1;
    for (int regionZ = villageRegionOf(area.minZ); regionZ <= villageRegionOf(area.maxZ); ++regionZ) {
        for (int regionX = villageRegionOf(area.minX); regionX <= villageRegionOf(area.maxX); ++regionX) {
            const std::shared_ptr<const VillagePlan> plan = villagePlan(terrain, regionX, regionZ);
            if (!plan->exists || !plan->claim.overlaps(area))
                continue;
            if (plantsBefore < 0)
                plantsBefore = countPlants(column);
            for (int z = area.minZ; z <= area.maxZ; ++z) {
                for (int x = area.minX; x <= area.maxX; ++x) {
                    if (plan->plaza.contains(x, z)) {
                        pave(column, *plan, x, z, true);
                        continue;
                    }
                    for (const VillageRect& road : plan->roads) {
                        if (road.contains(x, z)) {
                            pave(column, *plan, x, z, false);
                            break;
                        }
                    }
                }
            }
            for (const VillagePiece& piece : plan->pieces) {
                if (piece.footprint.grown(2).overlaps(area)) {
                    buildVillagePiece(column, piece, plan->style, plants);
                    ++stats.villagePieces;
                }
            }
        }
    }
    if (plantsBefore >= 0)
        stats.plants = static_cast<std::size_t>(static_cast<std::ptrdiff_t>(stats.plants) + countPlants(column) - plantsBefore);
}
}