#include "Features.hpp"

#include "Biomes.hpp"
#include "WorldGenerator.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>

namespace Engine::Voxel {
namespace {
class Random {
   public:
    explicit Random(std::uint32_t seed) : state(seed ? seed : 0x9e3779b9u) {}
    std::uint32_t next() noexcept
    {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return state;
    }
    float unit() noexcept { return static_cast<float>(next() >> 8) * (1.0f / 16777216.0f); }
    int range(int low, int high) noexcept { return low + static_cast<int>(next() % static_cast<std::uint32_t>(high - low + 1)); }
    bool chance(float probability) noexcept { return unit() < probability; }

   private:
    std::uint32_t state;
};

struct OreType {
    BlockId inStone;
    BlockId inDeepslate;
    int size;
    float perSection;
    int minY;
    int maxY;
    bool triangle;
};

constexpr std::array kOres{
    OreType{ Blocks::CoalOre, Blocks::DeepCoalOre, 17, 2.4f, 0, 200, false },
    OreType{ Blocks::IronOre, Blocks::DeepIronOre, 9, 2.2f, -24, 72, true },
    OreType{ Blocks::CopperOre, Blocks::DeepCopperOre, 10, 1.4f, -16, 112, true },
    OreType{ Blocks::GoldOre, Blocks::DeepGoldOre, 9, 0.7f, -64, 32, true },
    OreType{ Blocks::RedstoneOre, Blocks::DeepRedstoneOre, 8, 1.3f, -64, 15, false },
    OreType{ Blocks::LapisOre, Blocks::DeepLapisOre, 7, 0.7f, -32, 32, true },
    OreType{ Blocks::DiamondOre, Blocks::DeepDiamondOre, 6, 1.1f, -64, 16, false },
    OreType{ Blocks::Granite, 0, 40, 0.15f, 0, 64, false },
    OreType{ Blocks::Diorite, 0, 40, 0.15f, 0, 64, false },
    OreType{ Blocks::Andesite, 0, 40, 0.15f, 0, 64, false },
    OreType{ 0, Blocks::Tuff, 40, 0.30f, -64, 0, false },
    OreType{ Blocks::Dirt, 0, 33, 0.25f, 0, 160, false },
    OreType{ Blocks::Gravel, Blocks::Gravel, 33, 0.20f, -64, 100, false },
};

float weightAt(const OreType& ore, int y) noexcept
{
    if (y < ore.minY || y > ore.maxY)
        return 0.0f;
    if (!ore.triangle)
        return 1.0f;
    const float middle = 0.5f * static_cast<float>(ore.minY + ore.maxY);
    const float half = 0.5f * static_cast<float>(ore.maxY - ore.minY);
    return std::max(0.0f, 1.0f - std::fabs(static_cast<float>(y) - middle) / half) * 2.0f;
}

void placeVein(ColumnBuffer& column, const OreType& ore, Random& random, float centerX, float centerY, float centerZ, FeatureStats& stats)
{
    const float angle = random.unit() * 3.14159265f;
    const float reach = static_cast<float>(ore.size) / 8.0f;
    const float dx = std::sin(angle) * reach;
    const float dz = std::cos(angle) * reach;
    const float dy = (random.unit() - 0.5f) * 2.0f;
    const float sizeF = static_cast<float>(ore.size);

    const float maxRadius = (2.0f * sizeF / 16.0f + 1.0f) * 0.5f + 1.0f;
    const float margin = reach + maxRadius + 1.0f;
    if (centerX + margin < float(column.firstX()) || centerX - margin > float(column.firstX() + ChunkSize) ||
        centerZ + margin < float(column.firstZ()) || centerZ - margin > float(column.firstZ() + ChunkSize))
        return;

    for (int i = 0; i < ore.size; ++i) {
        const float t = ore.size > 1 ? static_cast<float>(i) / static_cast<float>(ore.size - 1) : 0.5f;
        const float x = centerX + dx * (1.0f - 2.0f * t);
        const float y = centerY + dy * (1.0f - 2.0f * t);
        const float z = centerZ + dz * (1.0f - 2.0f * t);
        const float radius = ((std::sin(3.14159265f * t) + 1.0f) * random.unit() * sizeF / 16.0f + 1.0f) * 0.5f;
        const float radiusSquared = radius * radius;
        for (int by = static_cast<int>(std::floor(y - radius)); by <= static_cast<int>(std::floor(y + radius)); ++by) {
            for (int bz = static_cast<int>(std::floor(z - radius)); bz <= static_cast<int>(std::floor(z + radius)); ++bz) {
                for (int bx = static_cast<int>(std::floor(x - radius)); bx <= static_cast<int>(std::floor(x + radius)); ++bx) {
                    if (!column.contains(bx, by, bz))
                        continue;
                    const float ex = (static_cast<float>(bx) + 0.5f - x);
                    const float ey = (static_cast<float>(by) + 0.5f - y);
                    const float ez = (static_cast<float>(bz) + 0.5f - z);
                    if (ex * ex + ey * ey + ez * ez > radiusSquared)
                        continue;
                    const BlockId current = column.get(bx, by, bz);
                    BlockId replacement = 0;
                    if (current == Blocks::Stone)
                        replacement = ore.inStone;
                    else if (current == Blocks::Deepslate)
                        replacement = ore.inDeepslate;
                    if (replacement != 0) {
                        column.set(bx, by, bz, replacement);
                        ++stats.oreBlocks;
                    }
                }
            }
        }
    }
}
}

void placeOres(ColumnBuffer& column, const OverworldConfig& config, FeatureStats& stats)
{
    const int columnX = floorDiv(column.firstX(), ChunkSize);
    const int columnZ = floorDiv(column.firstZ(), ChunkSize);
    const int topSection = std::min(floorDiv(column.highestBlock(), ChunkSize), floorDiv(kColumnTopY, ChunkSize));

    for (int sourceZ = columnZ - 1; sourceZ <= columnZ + 1; ++sourceZ) {
        for (int sourceX = columnX - 1; sourceX <= columnX + 1; ++sourceX) {
            for (int sourceY = WorldMinChunkY; sourceY <= topSection; ++sourceY) {
                for (std::size_t type = 0; type < kOres.size(); ++type) {
                    const OreType& ore = kOres[type];
                    const int centerY = sourceY * ChunkSize + ChunkSize / 2;
                    const float expected = ore.perSection * weightAt(ore, centerY);
                    if (expected <= 0.0f)
                        continue;
                    Random random(
                        hashCoords(config.seed ^ (0x0e2e0000u + static_cast<std::uint32_t>(type) * 0x1000193u), sourceX, sourceY, sourceZ));
                    int count = static_cast<int>(expected);
                    if (random.chance(expected - static_cast<float>(count)))
                        ++count;
                    for (int i = 0; i < count; ++i) {
                        const float x = static_cast<float>(sourceX * ChunkSize) + random.unit() * ChunkSize;
                        const float y = static_cast<float>(sourceY * ChunkSize) + random.unit() * ChunkSize;
                        const float z = static_cast<float>(sourceZ * ChunkSize) + random.unit() * ChunkSize;
                        if (y < static_cast<float>(ore.minY) || y > static_cast<float>(ore.maxY + 1))
                            continue;
                        placeVein(column, ore, random, x, y, z, stats);
                    }
                }
            }
        }
    }
}

namespace {
constexpr int kTreeCell = 4;
constexpr int kTreeReach = 7;

bool isLeaf(BlockId id) noexcept
{
    return id == Blocks::Leaves || id == Blocks::PineLeaves || id == Blocks::AutumnLeaves || id == Blocks::CherryLeaves ||
           id == Blocks::DarkOakLeaves;
}

class TreeBuilder {
   public:
    TreeBuilder(ColumnBuffer& column, Random& random, BlockId logBlock, BlockId leafBlock)
        : column(column), random(random), logBlock(logBlock), leafBlock(leafBlock)
    {}

    void log(int x, int y, int z) const
    {
        const BlockId current = column.get(x, y, z);
        if (current == Air || isLeaf(current))
            column.set(x, y, z, logBlock);
    }

    void leaf(int x, int y, int z) const
    {
        if (column.get(x, y, z) == Air)
            column.set(x, y, z, leafBlock);
    }

    void disc(float centerX, int y, float centerZ, float radius, float holes = 0.0f)
    {
        const int reach = static_cast<int>(std::ceil(radius));
        for (int dz = -reach - 1; dz <= reach + 1; ++dz) {
            for (int dx = -reach - 1; dx <= reach + 1; ++dx) {
                const int x = static_cast<int>(std::floor(centerX)) + dx;
                const int z = static_cast<int>(std::floor(centerZ)) + dz;
                const float ex = static_cast<float>(x) + 0.5f - centerX;
                const float ez = static_cast<float>(z) + 0.5f - centerZ;
                if (ex * ex + ez * ez <= radius * radius + 0.25f && !random.chance(holes))
                    leaf(x, y, z);
            }
        }
    }

    void blob(float centerX, float centerY, float centerZ, float radiusXZ, float radiusY, float holes)
    {
        const int reachXZ = static_cast<int>(std::ceil(radiusXZ));
        const int reachY = static_cast<int>(std::ceil(radiusY));
        for (int dy = -reachY; dy <= reachY; ++dy) {
            for (int dz = -reachXZ; dz <= reachXZ; ++dz) {
                for (int dx = -reachXZ; dx <= reachXZ; ++dx) {
                    const int x = static_cast<int>(std::floor(centerX)) + dx;
                    const int y = static_cast<int>(std::floor(centerY)) + dy;
                    const int z = static_cast<int>(std::floor(centerZ)) + dz;
                    const float ex = (static_cast<float>(x) + 0.5f - centerX) / radiusXZ;
                    const float ey = (static_cast<float>(y) + 0.5f - centerY) / radiusY;
                    const float ez = (static_cast<float>(z) + 0.5f - centerZ) / radiusXZ;
                    if (ex * ex + ey * ey + ez * ez <= 1.0f && !random.chance(holes))
                        leaf(x, y, z);
                }
            }
        }
    }

    ColumnBuffer& column;
    Random& random;
    BlockId logBlock;
    BlockId leafBlock;
};

bool groundSuits(TreeKind kind, BlockId ground) noexcept
{
    switch (kind) {
        case TreeKind::Cactus:
            return ground == Blocks::Sand || ground == Blocks::RedSand;
        case TreeKind::IceSpike:
            return ground == Blocks::Snow;
        case TreeKind::Spruce:
        case TreeKind::TallSpruce:
            return ground == Blocks::Grass || ground == Blocks::Podzol || ground == Blocks::Snow || ground == Blocks::Dirt;
        case TreeKind::Acacia:
            return ground == Blocks::DryGrass || ground == Blocks::Grass;
        default:
            return ground == Blocks::Grass || ground == Blocks::Podzol || ground == Blocks::Moss || ground == Blocks::DryGrass ||
                   ground == Blocks::Mud || ground == Blocks::Dirt;
    }
}

void logLine(const TreeBuilder& tree, int fromX, int fromY, int fromZ, int toX, int toY, int toZ)
{
    int x = fromX;
    int y = fromY;
    int z = fromZ;
    tree.log(x, y, z);
    while (x != toX || y != toY || z != toZ) {
        const int rx = std::abs(toX - x);
        const int ry = std::abs(toY - y);
        const int rz = std::abs(toZ - z);
        if (rx >= ry && rx >= rz)
            x += toX > x ? 1 : -1;
        else if (rz >= ry)
            z += toZ > z ? 1 : -1;
        else
            y += toY > y ? 1 : -1;
        tree.log(x, y, z);
    }
}

void rootDown(const TreeBuilder& tree, int x, int base, int z, int size)
{
    for (int dz = 0; dz < size; ++dz) {
        for (int dx = 0; dx < size; ++dx) {
            for (int y = base - 1; y >= base - 5; --y) {
                if (tree.column.get(x + dx, y, z + dz) != Air)
                    break;
                tree.log(x + dx, y, z + dz);
            }
        }
    }
}

void growOak(ColumnBuffer& column, Random& random, int x, int base, int z, BlockId wood, BlockId leaves)
{
    TreeBuilder tree(column, random, wood, leaves);
    const int height = random.range(4, 6);
    const int top = base + height - 1;
    for (int dy = -2; dy <= 1; ++dy) {
        const int radius = dy < 0 ? 2 : 1;
        for (int dz = -radius; dz <= radius; ++dz) {
            for (int dx = -radius; dx <= radius; ++dx) {
                const bool corner = std::abs(dx) == radius && std::abs(dz) == radius;
                if (corner && (dy >= 0 || random.chance(0.5f)))
                    continue;
                tree.leaf(x + dx, top + dy, z + dz);
            }
        }
    }
    for (int y = base; y <= top; ++y)
        tree.log(x, y, z);
}

void growFancyOak(ColumnBuffer& column, Random& random, int x, int base, int z, BlockId wood, BlockId leaves)
{
    TreeBuilder tree(column, random, wood, leaves);
    const int height = random.range(8, 11);
    const int top = base + height - 1;
    tree.blob(static_cast<float>(x) + 0.5f, static_cast<float>(top - 1), static_cast<float>(z) + 0.5f, 3.9f, 3.1f, 0.08f);
    for (int branch = 0; branch < 3; ++branch) {
        const float angle = random.unit() * 6.2831853f + static_cast<float>(branch) * 2.0943951f;
        const int length = random.range(2, 3);
        const int startY = base + height / 2 + random.range(0, 2);
        const int endX = x + static_cast<int>(std::lround(std::cos(angle) * static_cast<float>(length)));
        const int endZ = z + static_cast<int>(std::lround(std::sin(angle) * static_cast<float>(length)));
        const int endY = startY + length / 2 + 1;
        logLine(tree, x, startY, z, endX, endY, endZ);
        tree.blob(static_cast<float>(endX) + 0.5f, static_cast<float>(endY) + 0.5f, static_cast<float>(endZ) + 0.5f, 2.3f, 1.8f, 0.1f);
    }
    for (int y = base; y <= top; ++y)
        tree.log(x, y, z);
}

void growSpruce(ColumnBuffer& column, Random& random, int x, int base, int z, bool tall)
{
    TreeBuilder tree(column, random, Blocks::PineWood, Blocks::PineLeaves);
    const int height = tall ? random.range(12, 18) : random.range(6, 9);
    const int top = base + height - 1;
    static constexpr std::array<int, 12> kPattern{ 0, 1, 2, 1, 2, 3, 2, 3, 2, 3, 3, 3 };
    const int maxRadius = tall ? 4 : 3;
    const int lowest = base + 2;
    for (int y = top + 1; y >= lowest; --y) {
        const int i = top + 1 - y;
        int radius = i < static_cast<int>(kPattern.size()) ? kPattern[static_cast<std::size_t>(i)] : 3;
        if (tall && i > 8)
            radius = std::min(maxRadius, radius + (i - 6) / 4);
        radius = std::min(radius, maxRadius);
        for (int dz = -radius; dz <= radius; ++dz)
            for (int dx = -radius; dx <= radius; ++dx)
                if (std::abs(dx) + std::abs(dz) <= radius + (radius > 1 ? 1 : 0))
                    tree.leaf(x + dx, y, z + dz);
    }
    for (int y = base; y <= top; ++y)
        tree.log(x, y, z);
}

void growDarkOak(ColumnBuffer& column, Random& random, int x, int base, int z)
{
    TreeBuilder tree(column, random, Blocks::DarkOakLog, Blocks::DarkOakLeaves);
    const int height = random.range(6, 8);
    const int top = base + height - 1;
    const float centerX = static_cast<float>(x) + 1.0f;
    const float centerZ = static_cast<float>(z) + 1.0f;
    tree.disc(centerX, top + 2, centerZ, 2.2f);
    tree.disc(centerX, top + 1, centerZ, 3.6f, 0.04f);
    tree.disc(centerX, top, centerZ, 4.3f, 0.06f);
    tree.disc(centerX, top - 1, centerZ, 3.4f, 0.12f);
    for (int y = base; y <= top + 1; ++y)
        for (int dz = 0; dz <= 1; ++dz)
            for (int dx = 0; dx <= 1; ++dx)
                tree.log(x + dx, y, z + dz);
    rootDown(tree, x, base, z, 2);
}

void growAcacia(ColumnBuffer& column, Random& random, int x, int base, int z)
{
    TreeBuilder tree(column, random, Blocks::Wood, Blocks::Leaves);
    const int straight = random.range(3, 4);
    const int direction = random.range(0, 3);
    static constexpr std::array<std::array<int, 2>, 4> kDirections{ { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } } };
    const int stepX = kDirections[static_cast<std::size_t>(direction)][0];
    const int stepZ = kDirections[static_cast<std::size_t>(direction)][1];
    int y = base;
    for (; y < base + straight; ++y)
        tree.log(x, y, z);
    int cx = x;
    int cz = z;
    const int bends = random.range(2, 3);
    for (int i = 0; i < bends; ++i) {
        cx += stepX;
        cz += stepZ;
        tree.log(cx, y - 1, cz);
        tree.log(cx, y, cz);
        ++y;
    }
    --y;
    tree.disc(static_cast<float>(cx) + 0.5f, y, static_cast<float>(cz) + 0.5f, 3.2f, 0.05f);
    tree.disc(static_cast<float>(cx) + 0.5f, y + 1, static_cast<float>(cz) + 0.5f, 2.0f);
}

void growJungle(ColumnBuffer& column, Random& random, int x, int base, int z, bool giant)
{
    TreeBuilder tree(column, random, Blocks::Wood, Blocks::Leaves);
    if (!giant) {
        const int height = random.range(8, 13);
        const int top = base + height - 1;
        tree.disc(static_cast<float>(x) + 0.5f, top + 1, static_cast<float>(z) + 0.5f, 1.8f);
        tree.disc(static_cast<float>(x) + 0.5f, top, static_cast<float>(z) + 0.5f, 3.3f, 0.05f);
        tree.disc(static_cast<float>(x) + 0.5f, top - 1, static_cast<float>(z) + 0.5f, 3.6f, 0.08f);
        tree.disc(static_cast<float>(x) + 0.5f, top - 2, static_cast<float>(z) + 0.5f, 2.6f, 0.15f);
        for (int y = base; y <= top; ++y)
            tree.log(x, y, z);
        return;
    }
    const int height = random.range(18, 26);
    const int top = base + height - 1;
    const float centerX = static_cast<float>(x) + 1.0f;
    const float centerZ = static_cast<float>(z) + 1.0f;
    tree.disc(centerX, top + 2, centerZ, 2.5f);
    tree.disc(centerX, top + 1, centerZ, 4.4f, 0.04f);
    tree.disc(centerX, top, centerZ, 5.2f, 0.07f);
    tree.disc(centerX, top - 1, centerZ, 4.6f, 0.12f);
    tree.disc(centerX, top - 3, centerZ, 3.0f, 0.3f);
    for (int y = base; y <= top + 1; ++y)
        for (int dz = 0; dz <= 1; ++dz)
            for (int dx = 0; dx <= 1; ++dx)
                tree.log(x + dx, y, z + dz);
    rootDown(tree, x, base, z, 2);
}

void growCherry(ColumnBuffer& column, Random& random, int x, int base, int z)
{
    TreeBuilder tree(column, random, Blocks::CherryLog, Blocks::CherryLeaves);
    const int height = random.range(5, 7);
    const int bendAt = base + height / 2;
    const int stepX = random.range(-1, 1);
    int cx = x;
    for (int y = base; y < base + height; ++y) {
        if (y == bendAt)
            cx += stepX;
        tree.log(cx, y, z);
        if (y == bendAt)
            tree.log(x, y, z);
    }
    const int top = base + height - 1;
    tree.blob(static_cast<float>(cx) + 0.5f, static_cast<float>(top), static_cast<float>(z) + 0.5f, 4.6f, 2.7f, 0.1f);
}

void growCactus(ColumnBuffer& column, Random& random, int x, int base, int z)
{
    const int height = random.range(1, 3);
    for (int y = base; y < base + height; ++y)
        column.set(x, y, z, Blocks::Cactus);
}

void growIceSpike(ColumnBuffer& column, Random& random, int x, int base, int z)
{
    const int height = random.range(7, 24);
    const float baseRadius = 1.4f + random.unit() * 1.6f;
    for (int i = -1; i <= height; ++i) {
        const float radius = baseRadius * (1.0f - static_cast<float>(i) / static_cast<float>(height + 1));
        const int reach = static_cast<int>(std::ceil(radius));
        for (int dz = -reach; dz <= reach; ++dz) {
            for (int dx = -reach; dx <= reach; ++dx) {
                if (static_cast<float>(dx * dx + dz * dz) <= radius * radius + 0.3f) {
                    const BlockId current = column.get(x + dx, base + i, z + dz);
                    if (current == Air || current == Blocks::Snow)
                        column.set(x + dx, base + i, z + dz, Blocks::PackedIce);
                }
            }
        }
    }
}
}

namespace {
bool inClearing(const OverworldConfig& config, int x, int z) noexcept
{
    for (const TreeClearing& area : config.treeClearings)
        if (x >= area.minX - kTreeReach && x <= area.maxX + kTreeReach && z >= area.minZ - kTreeReach && z <= area.maxZ + kTreeReach)
            return true;
    return false;
}
}

void placeTrees(ColumnBuffer& column, const OverworldConfig& config, const TerrainModel& terrain, FeatureStats& stats)
{
    const int sea = terrain.seaLevel();
    const int firstCellX = floorDiv(column.firstX() - kTreeReach, kTreeCell);
    const int lastCellX = floorDiv(column.firstX() + ChunkSize - 1 + kTreeReach, kTreeCell);
    const int firstCellZ = floorDiv(column.firstZ() - kTreeReach, kTreeCell);
    const int lastCellZ = floorDiv(column.firstZ() + ChunkSize - 1 + kTreeReach, kTreeCell);

    for (int cellZ = firstCellZ; cellZ <= lastCellZ; ++cellZ) {
        for (int cellX = firstCellX; cellX <= lastCellX; ++cellX) {
            const std::uint32_t hash = hashCoords(config.seed ^ 0x7ee5eedu, cellX, 17, cellZ);
            const int rootX = cellX * kTreeCell + static_cast<int>(hash & 3u);
            const int rootZ = cellZ * kTreeCell + static_cast<int>((hash >> 2) & 3u);
            const int roll = static_cast<int>((hash >> 8) % 100u);
            if (roll >= 72)
                continue;

            if (inClearing(config, rootX, rootZ))
                continue;
            const int top = terrain.topSolid(rootX, rootZ);
            if (top < sea)
                continue;
            const ColumnInfo info = describeColumn(terrain, rootX, rootZ, top);
            const Vegetation vegetation = vegetationOf(info.biome);
            if (roll >= vegetation.percent || info.flooded || info.slope > 1.4f)
                continue;
            if (info.shape.height > static_cast<float>(sea + 3) && terrain.entranceNoise(rootX, rootZ) > 0.25)
                continue;
            const TreeKind kind = vegetation.kinds[(hash >> 20) % 3u];
            if (kind == TreeKind::None || !groundSuits(kind, info.topBlock))
                continue;
            if (top + 1 > kColumnTopY - 30)
                continue;

            Random random(hash ^ 0x5bd1e995u);
            const int base = top + 1;
            switch (kind) {
                case TreeKind::Oak:
                    growOak(column, random, rootX, base, rootZ, Blocks::Wood, Blocks::Leaves);
                    break;
                case TreeKind::FancyOak:
                    growFancyOak(column, random, rootX, base, rootZ, Blocks::Wood, Blocks::Leaves);
                    break;
                case TreeKind::Birch:
                    growOak(column, random, rootX, base, rootZ, Blocks::BirchWood, Blocks::Leaves);
                    break;
                case TreeKind::Spruce:
                    growSpruce(column, random, rootX, base, rootZ, false);
                    break;
                case TreeKind::TallSpruce:
                    growSpruce(column, random, rootX, base, rootZ, true);
                    break;
                case TreeKind::DarkOak:
                    growDarkOak(column, random, rootX, base, rootZ);
                    break;
                case TreeKind::Acacia:
                    growAcacia(column, random, rootX, base, rootZ);
                    break;
                case TreeKind::Jungle:
                    growJungle(column, random, rootX, base, rootZ, false);
                    break;
                case TreeKind::JungleGiant:
                    growJungle(column, random, rootX, base, rootZ, true);
                    break;
                case TreeKind::Cherry:
                    growCherry(column, random, rootX, base, rootZ);
                    break;
                case TreeKind::Cactus:
                    growCactus(column, random, rootX, base, rootZ);
                    break;
                case TreeKind::IceSpike:
                    growIceSpike(column, random, rootX, base, rootZ);
                    break;
                default:
                    break;
            }
            if (column.contains(rootX, base, rootZ))
                ++stats.trees;
        }
    }
}

namespace {
constexpr int kRockCell = 18;
constexpr int kRockReach = 8;

struct Rocks {
    std::uint8_t percent = 0;
    float minRadius = 1.5f;
    float maxRadius = 2.5f;
    std::array<BlockId, 4> stones{};
};

Rocks rocksOf(Biome biome) noexcept
{
    using namespace Blocks;
    switch (biome) {
        case Biome::Taiga:
            return { 26, 1.8f, 3.3f, { Moss, Moss, Cobblestone, Stone } };
        case Biome::SnowyTaiga:
            return { 16, 1.8f, 3.0f, { Stone, Cobblestone, Andesite, Stone } };
        case Biome::Forest:
        case Biome::BirchForest:
            return { 7, 1.5f, 2.6f, { Moss, Cobblestone, Stone, Moss } };
        case Biome::DarkForest:
            return { 12, 1.6f, 2.8f, { Moss, Moss, Cobblestone, Stone } };
        case Biome::Plains:
            return { 3, 1.5f, 2.3f, { Stone, Andesite, Granite, Stone } };
        case Biome::Meadow:
            return { 9, 1.6f, 2.8f, { Stone, Andesite, Granite, Stone } };
        case Biome::Jungle:
            return { 12, 1.6f, 2.8f, { Moss, Moss, Cobblestone, Moss } };
        case Biome::Savanna:
            return { 6, 1.6f, 2.8f, { Granite, Andesite, Granite, Stone } };
        case Biome::WindsweptHills:
            return { 42, 2.0f, 4.6f, { Stone, Andesite, Cobblestone, Stone } };
        case Biome::StonyShore:
            return { 36, 1.6f, 3.2f, { Stone, Andesite, Gravel, Stone } };
        case Biome::Desert:
            return { 8, 1.6f, 3.0f, { Sandstone, Sandstone, Sandstone, Cobblestone } };
        case Biome::Badlands:
            return { 22, 2.0f, 4.2f, { Terracotta, TerracottaOrange, TerracottaBrown, Terracotta } };
        case Biome::Grove:
        case Biome::SnowySlopes:
            return { 14, 1.6f, 3.0f, { Stone, Andesite, Stone, Calcite } };
        default:
            return {};
    }
}

void growRock(ColumnBuffer& column,
              const TerrainModel& terrain,
              std::uint32_t seed,
              const Rocks& rocks,
              int rootX,
              int top,
              int rootZ,
              FeatureStats& stats)
{
    Random random(seed ^ 0x2f6b9c1du);
    const float radius = rocks.minRadius + (rocks.maxRadius - rocks.minRadius) * random.unit();
    const float radiusX = radius * (0.85f + 0.3f * random.unit());
    const float radiusZ = radius * (0.85f + 0.3f * random.unit());
    const float radiusY = radius * (0.72f + 0.2f * random.unit());
    const float centerY = static_cast<float>(top) + 0.45f;

    const int reachX = static_cast<int>(std::ceil(radiusX)) + 1;
    const int reachZ = static_cast<int>(std::ceil(radiusZ)) + 1;
    const int reachY = static_cast<int>(std::ceil(radiusY)) + 1;
    for (int dz = -reachZ; dz <= reachZ; ++dz) {
        for (int dx = -reachX; dx <= reachX; ++dx) {
            const int x = rootX + dx;
            const int z = rootZ + dz;
            const int ground = terrain.topSolid(x, z);
            if (!column.contains(x, top, z) || ground < terrain.seaLevel())
                continue;
            std::array<std::pair<int, BlockId>, 24> blocks{};
            int count = 0;
            for (int y = top - reachY; y <= top + reachY + 1 && count < static_cast<int>(blocks.size()); ++y) {
                const float ex = static_cast<float>(dx) / radiusX;
                const float ey = (static_cast<float>(y) + 0.5f - centerY) / radiusY;
                const float ez = static_cast<float>(dz) / radiusZ;
                const std::uint32_t hash = hashCoords(seed ^ 0x9d2c5680u, x, y, z);
                if (ex * ex + ey * ey + ez * ez >= 1.0f + 0.5f * (unitFloat(hash) - 0.6f) || y <= ground)
                    continue;
                blocks[static_cast<std::size_t>(count++)] = { y, rocks.stones[(hash >> 9) & 3u] };
            }
            if (count == 0 || blocks[0].first - ground - 1 > kRockReach)
                continue;
            for (int y = ground + 1; y < blocks[0].first; ++y) {
                if (column.get(x, y, z) != Air)
                    break;
                column.set(x, y, z, blocks[0].second);
                ++stats.rockBlocks;
            }
            for (int i = 0; i < count; ++i) {
                const auto& [y, stone] = blocks[static_cast<std::size_t>(i)];
                if (column.get(x, y, z) != Air)
                    continue;
                column.set(x, y, z, stone);
                ++stats.rockBlocks;
            }
        }
    }
}
}

void placeRocks(ColumnBuffer& column, const OverworldConfig& config, const TerrainModel& terrain, FeatureStats& stats)
{
    const int sea = terrain.seaLevel();
    const int firstCellX = floorDiv(column.firstX() - kRockReach, kRockCell);
    const int lastCellX = floorDiv(column.firstX() + ChunkSize - 1 + kRockReach, kRockCell);
    const int firstCellZ = floorDiv(column.firstZ() - kRockReach, kRockCell);
    const int lastCellZ = floorDiv(column.firstZ() + ChunkSize - 1 + kRockReach, kRockCell);

    for (int cellZ = firstCellZ; cellZ <= lastCellZ; ++cellZ) {
        for (int cellX = firstCellX; cellX <= lastCellX; ++cellX) {
            for (int index = 0; index < 2; ++index) {
                const std::uint32_t hash = hashCoords(config.seed ^ 0x40c4eefu, cellX, 31 + index, cellZ);
                const int rootX = cellX * kRockCell + static_cast<int>(hash % static_cast<std::uint32_t>(kRockCell));
                const int rootZ = cellZ * kRockCell + static_cast<int>((hash >> 8) % static_cast<std::uint32_t>(kRockCell));
                const int roll = static_cast<int>((hash >> 16) % 100u);
                if (roll >= 45 || inClearing(config, rootX, rootZ))
                    continue;
                const int top = terrain.topSolid(rootX, rootZ);
                if (top < sea)
                    continue;
                const ColumnInfo info = describeColumn(terrain, rootX, rootZ, top);
                const Rocks rocks = rocksOf(info.biome);
                if (roll >= rocks.percent || info.flooded || info.slope > 1.25f || top + 10 > kColumnTopY)
                    continue;
                growRock(column, terrain, hash, rocks, rootX, top, rootZ, stats);
            }
        }
    }
}

namespace {
float patchNoise(std::uint32_t seed, int x, int z, float cell) noexcept
{
    const float fx = static_cast<float>(x) / cell;
    const float fz = static_cast<float>(z) / cell;
    const int x0 = static_cast<int>(std::floor(fx));
    const int z0 = static_cast<int>(std::floor(fz));
    const auto smooth = [](float t) { return t * t * (3.0f - 2.0f * t); };
    const float tx = smooth(fx - static_cast<float>(x0));
    const float tz = smooth(fz - static_cast<float>(z0));
    const auto corner = [&](int cx, int cz) { return unitFloat(hashCoords(seed, cx, 5, cz)); };
    const float low = corner(x0, z0) + (corner(x0 + 1, z0) - corner(x0, z0)) * tx;
    const float high = corner(x0, z0 + 1) + (corner(x0 + 1, z0 + 1) - corner(x0, z0 + 1)) * tx;
    return low + (high - low) * tz;
}

struct Cover {
    float grass = 0.0f;
    float tall = 0.0f;
    float fern = 0.0f;
    float bush = 0.0f;
    float mushroom = 0.0f;
    float heather = 0.0f;
    float deadBush = 0.0f;
    float flowers = 0.0f;
    float patchAbove = 0.62f;
    std::array<BlockId, 5> flowerKinds{};
};

Cover coverOf(Biome biome) noexcept
{
    using namespace Blocks;
    switch (biome) {
        case Biome::Plains:
            return { .grass = 0.30f,
                     .tall = 0.07f,
                     .bush = 0.004f,
                     .flowers = 0.10f,
                     .patchAbove = 0.66f,
                     .flowerKinds = { Dandelion, Poppy, OxeyeDaisy, Cornflower } };
        case Biome::Meadow:
            return { .grass = 0.30f,
                     .tall = 0.10f,
                     .flowers = 0.24f,
                     .patchAbove = 0.45f,
                     .flowerKinds = { Dandelion, Cornflower, OxeyeDaisy, Allium, PinkTulip } };
        case Biome::Forest:
            return { .grass = 0.20f,
                     .fern = 0.04f,
                     .bush = 0.008f,
                     .mushroom = 0.004f,
                     .flowers = 0.05f,
                     .patchAbove = 0.72f,
                     .flowerKinds = { Dandelion, Poppy, Allium } };
        case Biome::BirchForest:
            return { .grass = 0.20f,
                     .fern = 0.03f,
                     .bush = 0.006f,
                     .flowers = 0.06f,
                     .patchAbove = 0.70f,
                     .flowerKinds = { Cornflower, OxeyeDaisy, Dandelion } };
        case Biome::DarkForest:
            return { .grass = 0.08f, .fern = 0.09f, .bush = 0.006f, .mushroom = 0.02f };
        case Biome::Taiga:
            return { .grass = 0.10f, .fern = 0.16f, .bush = 0.01f, .mushroom = 0.004f, .heather = 0.01f };
        case Biome::SnowyTaiga:
            return { .fern = 0.03f };
        case Biome::Jungle:
            return { .grass = 0.22f, .tall = 0.16f, .fern = 0.14f, .bush = 0.08f };
        case Biome::Swamp:
            return { .grass = 0.16f, .tall = 0.10f, .fern = 0.02f, .mushroom = 0.02f };
        case Biome::Savanna:
            return { .grass = 0.32f, .tall = 0.16f, .bush = 0.02f, .deadBush = 0.006f };
        case Biome::Desert:
            return { .deadBush = 0.012f };
        case Biome::Badlands:
            return { .deadBush = 0.025f };
        case Biome::WindsweptHills:
            return { .grass = 0.14f, .fern = 0.02f, .bush = 0.012f, .heather = 0.035f };
        case Biome::CherryGrove:
            return {
                .grass = 0.22f, .tall = 0.05f, .flowers = 0.20f, .patchAbove = 0.45f, .flowerKinds = { PinkTulip, PinkTulip, Allium }
            };
        case Biome::River:
            return { .grass = 0.16f, .tall = 0.03f };
        default:
            return {};
    }
}

bool isGrassy(BlockId ground) noexcept
{
    return ground == Blocks::Grass || ground == Blocks::DryGrass || ground == Blocks::Moss || ground == Blocks::Podzol ||
           ground == Blocks::Dirt || ground == Blocks::CoarseDirt;
}

bool isDrySoil(BlockId ground) noexcept
{
    return ground == Blocks::Sand || ground == Blocks::RedSand || ground == Blocks::DryGrass || ground == Blocks::Dirt ||
           ground == Blocks::CoarseDirt || ground == Blocks::Terracotta || ground == Blocks::TerracottaOrange;
}

BlockId coverFor(const Cover& cover, BlockId ground, float roll, float pick, float patch) noexcept
{
    float edge = 0.0f;
    const auto takes = [&](float chance) {
        edge += chance;
        return roll < edge;
    };

    if (isGrassy(ground) && cover.flowers > 0.0f && patch > cover.patchAbove && cover.flowerKinds[0] != 0 && takes(cover.flowers)) {
        std::size_t kinds = 0;
        while (kinds < cover.flowerKinds.size() && cover.flowerKinds[kinds] != 0)
            ++kinds;
        return cover.flowerKinds[std::min(kinds - 1, static_cast<std::size_t>(pick * static_cast<float>(kinds)))];
    }
    if (isGrassy(ground)) {
        if (takes(cover.tall))
            return Blocks::TallGrass;
        if (takes(cover.grass))
            return Blocks::ShortGrass;
        if (ground != Blocks::DryGrass && takes(cover.fern))
            return Blocks::Fern;
        if (takes(cover.bush))
            return Blocks::Bush;
        if (takes(cover.heather))
            return Blocks::Heather;
        if (ground != Blocks::DryGrass && takes(cover.mushroom))
            return pick < 0.5f ? Blocks::RedMushroom : Blocks::BrownMushroom;
    }
    if (isDrySoil(ground) && takes(cover.deadBush))
        return Blocks::DeadBush;
    return Air;
}

bool wetBeside(const TerrainModel& terrain, int x, int z, int ground) noexcept
{
    constexpr std::array<std::array<int, 2>, 4> kBeside{ { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } } };
    for (const auto& step : kBeside)
        if (terrain.topSolid(x + step[0], z + step[1]) < ground)
            return true;
    return false;
}
}

void placeGroundCover(ColumnBuffer& column,
                      const OverworldConfig& config,
                      const TerrainModel& terrain,
                      std::span<const int> tops,
                      std::span<const ColumnInfo> infos,
                      FeatureStats& stats)
{
    const int sea = terrain.seaLevel();
    for (int lz = 0; lz < ChunkSize; ++lz) {
        for (int lx = 0; lx < ChunkSize; ++lx) {
            const std::size_t at = static_cast<std::size_t>(lz * ChunkSize + lx);
            const int x = column.firstX() + lx;
            const int z = column.firstZ() + lz;
            const int top = tops[at];
            if (top < sea - 1 || top + 2 > kColumnTopY || column.get(x, top + 1, z) != Air)
                continue;
            const BlockId ground = column.get(x, top, z);
            if (!canSupportPlant(ground))
                continue;
            const ColumnInfo& info = infos[at];
            if (info.flooded)
                continue;

            const std::uint32_t hash = hashCoords(config.seed ^ 0xf10e7eu, x, 29, z);
            const float roll = unitFloat(hash);
            const float pick = unitFloat(mixBits(hash ^ 0x68e31da4u));

            if (top == sea - 1 && (ground == Blocks::Sand || isGrassy(ground) || ground == Blocks::Mud) &&
                info.climate.temperature > -0.4f) {
                const float clump = patchNoise(config.seed ^ 0x5ea5eedu, x, z, 9.0f);
                if (clump > 0.4f && roll < 0.22f && wetBeside(terrain, x, z, top)) {
                    const int height = 1 + static_cast<int>(pick * 3.0f);
                    for (int i = 0; i < height; ++i) {
                        if (column.get(x, top + 1 + i, z) != Air)
                            break;
                        column.set(x, top + 1 + i, z, Blocks::SugarCane);
                        ++stats.plants;
                    }
                    continue;
                }
            }

            const float patch = patchNoise(config.seed ^ 0xf10a35u, x, z, 11.0f);
            const BlockId plant = coverFor(coverOf(info.biome), ground, roll, pick, patch);
            if (plant != Air) {
                column.set(x, top + 1, z, plant);
                ++stats.plants;
            }
        }
    }
}
}
