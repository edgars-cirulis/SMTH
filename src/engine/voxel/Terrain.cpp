#include "Terrain.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <utility>

namespace Engine::Voxel {
namespace {
constexpr float kNoiseScale = 0.50f;
constexpr float kNoiseLimit = 1.0f;
constexpr float kNoiseMax = kNoiseScale * kNoiseLimit;
constexpr float kGradientMiddle = 128.0f;
constexpr float kGradientRange = 128.0f;
constexpr float kOffsetBias = 0.50375f;

std::uint64_t subSeed(std::uint32_t seed, std::uint32_t tag) noexcept
{
    return (static_cast<std::uint64_t>(mixBits(seed ^ (tag * 0x9e3779b9u))) << 32) | mixBits(seed + tag * 0x85ebca6bu + 0x165667b1u);
}

float smooth(float value, float from, float to) noexcept
{
    const float t = std::clamp((value - from) / (to - from), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float mix(float a, float b, float t) noexcept
{
    return a + (b - a) * t;
}

struct Knot {
    float x;
    float y;
    float slope;
};

template <std::size_t N>
float spline(const std::array<Knot, N>& knots, float x) noexcept
{
    if (x <= knots.front().x)
        return knots.front().y;
    if (x >= knots.back().x)
        return knots.back().y;
    std::size_t i = 1;
    while (x > knots[i].x)
        ++i;
    const Knot& a = knots[i - 1];
    const Knot& b = knots[i];
    const float width = b.x - a.x;
    const float t = (x - a.x) / width;
    const float t2 = t * t;
    const float t3 = t2 * t;
    return (2.0f * t3 - 3.0f * t2 + 1.0f) * a.y + (t3 - 2.0f * t2 + t) * width * a.slope + (-2.0f * t3 + 3.0f * t2) * b.y +
           (t3 - t2) * width * b.slope;
}

constexpr std::array<Knot, 10> kBase{ {
    { -1.20f, 0.044f, 0.0f },
    { -1.02f, -0.2222f, 0.0f },
    { -0.51f, -0.2222f, 0.0f },
    { -0.44f, -0.12f, 0.0f },
    { -0.18f, -0.12f, 0.0f },
    { -0.15f, -0.02f, 0.0f },
    { -0.10f, 0.012f, 0.0f },
    { 0.03f, 0.05f, 0.0f },
    { 0.30f, 0.085f, 0.0f },
    { 1.00f, 0.13f, 0.0f },
} };

constexpr std::array<Knot, 8> kErosionLift{ {
    { -1.000f, 1.00f, 0.0f },
    { -0.780f, 0.95f, 0.0f },
    { -0.375f, 0.62f, 0.0f },
    { -0.2225f, 0.40f, 0.0f },
    { 0.050f, 0.20f, 0.0f },
    { 0.450f, 0.05f, 0.0f },
    { 0.550f, 0.02f, 0.0f },
    { 1.000f, 0.00f, 0.0f },
} };

constexpr std::array<Knot, 6> kPeakLift{ {
    { -1.00f, -0.20f, 0.0f },
    { -0.85f, -0.14f, 0.0f },
    { -0.20f, 0.06f, 0.0f },
    { 0.20f, 0.30f, 0.0f },
    { 0.70f, 0.70f, 0.0f },
    { 1.00f, 1.00f, 0.0f },
} };

constexpr std::array<Knot, 8> kFactor{ {
    { -1.000f, 0.75f, 0.0f },
    { -0.780f, 0.85f, 0.0f },
    { -0.375f, 1.50f, 0.0f },
    { -0.2225f, 2.40f, 0.0f },
    { 0.050f, 4.00f, 0.0f },
    { 0.450f, 5.80f, 0.0f },
    { 0.550f, 6.25f, 0.0f },
    { 1.000f, 6.30f, 0.0f },
} };
constexpr float kSeaFactor = 6.3f;
constexpr float kMaxJaggedness = 0.44f;

struct Shaping {
    float offset = 0.0f;
    float factor = kSeaFactor;
    float jaggedness = 0.0f;
};

Shaping shaping(const Climate& climate) noexcept
{
    const float c = climate.continentalness;
    const float erosion = climate.erosion;
    const float peaks = climate.peaksValleys;

    Shaping result;
    result.offset = spline(kBase, c);

    const float inland = smooth(c, -0.05f, 0.45f);
    const float land = smooth(c, -0.19f, -0.06f);
    const float lift = spline(kErosionLift, erosion) * spline(kPeakLift, peaks);
    result.offset += lift * (0.25f + 0.75f * inland) * land;

    const float valley = smooth(peaks, -0.78f, -0.92f) * smooth(c, -0.17f, -0.09f);
    const float bed = -0.035f - 0.04f * smooth(peaks, -0.92f, -1.0f);
    result.offset = mix(result.offset, std::min(result.offset, bed), valley);

    result.factor = mix(kSeaFactor, spline(kFactor, erosion), smooth(c, -0.19f, 0.03f));

    result.jaggedness = smooth(c, 0.03f, 0.30f) * smooth(-erosion, 0.2225f, 0.78f) * smooth(peaks, 0.20f, 0.90f) * kMaxJaggedness;
    if (climate.weirdness > 0.0f)
        result.jaggedness *= 0.6f;
    return result;
}

float noiseFadeEnd(float factor) noexcept
{
    return mix(36.0f, 14.0f, smooth(factor, 1.0f, 5.0f));
}
}

namespace {
std::uint64_t nextModelId() noexcept
{
    static std::atomic<std::uint64_t> counter{ 1 };
    return counter.fetch_add(1, std::memory_order_relaxed);
}
}

TerrainModel::TerrainModel(std::uint32_t seed, int seaLevel)
    : worldSeed(seed)
    , sea(seaLevel)
    , modelId(nextModelId())
    , continentalness(subSeed(seed, 1), 2048.0, { 1, 1, 2, 2, 2, 1, 1 }, 0.50)
    , erosion(subSeed(seed, 2), 2048.0, { 1, 1, 0, 1, 1 }, 0.45)
    , weirdness(subSeed(seed, 3), 512.0, { 1, 2, 1 }, 0.45)
    , temperature(subSeed(seed, 4), 4096.0, { 1, 1, 1 }, 0.42)
    , humidity(subSeed(seed, 5), 1024.0, { 1, 1 }, 0.40)
    , shift(subSeed(seed, 6), 32.0, { 1, 1, 1 }, 0.35)
    , jagged(subSeed(seed, 7), 3, 44.0, 1.5, 0.8)
    , relief(subSeed(seed, 8), 4, 90.0, 1.6, 0.5)
    , patch(subSeed(seed, 9), 2, 22.0, 2.4)
    , blend(subSeed(seed, 18), 3, 44.0, 2.2)
    , fringe(subSeed(seed, 19), 2, 14.0, 2.4)
    , rarity(subSeed(seed, 10), 2, 520.0, 2.4)
    , entrance(subSeed(seed, 11), 2, 110.0, 2.4)
    , aquifer(subSeed(seed, 17), 2, 150.0, 2.4)
    , cheese(subSeed(seed, 12), 3, 96.0, 2.6)
    , tunnelA(subSeed(seed, 13), 2, 120.0, 2.6)
    , tunnelB(subSeed(seed, 14), 2, 120.0, 2.6)
    , noodleA(subSeed(seed, 15), 2, 56.0, 2.6)
    , noodleB(subSeed(seed, 16), 2, 56.0, 2.6)
{}

void TerrainModel::terrainClimate(int x, int z, Climate& climate) const noexcept
{
    const double sx = x + 16.0 * shift.sample(x, z);
    const double sz = z + 16.0 * shift.sample(z, x);
    climate.continentalness = static_cast<float>(std::clamp(continentalness.sample(sx, sz), -1.2, 1.2));
    climate.erosion = static_cast<float>(std::clamp(erosion.sample(sx, sz), -1.2, 1.2));
    climate.weirdness = static_cast<float>(std::clamp(weirdness.sample(sx, sz), -1.2, 1.2));
    climate.peaksValleys = 1.0f - 3.0f * std::fabs(std::fabs(climate.weirdness) - 2.0f / 3.0f);
}

void TerrainModel::biomeClimate(int x, int z, Climate& climate) const noexcept
{
    const double sx = x + 16.0 * shift.sample(x, z);
    const double sz = z + 16.0 * shift.sample(z, x);
    climate.temperature = static_cast<float>(std::clamp(temperature.sample(sx, sz), -1.2, 1.2));
    climate.humidity = static_cast<float>(std::clamp(humidity.sample(sx, sz), -1.2, 1.2));
}

Climate TerrainModel::climate(int x, int z) const noexcept
{
    Climate result;
    terrainClimate(x, z, result);
    biomeClimate(x, z, result);
    return result;
}

Climate TerrainModel::cellClimate(int x, int z) const noexcept
{
    return climate(floorDiv(x, 4) * 4 + 2, floorDiv(z, 4) * 4 + 2);
}

TerrainModel::Column TerrainModel::column(int x, int z) const noexcept
{
    struct Entry {
        std::uint64_t owner = 0;
        int x = 0;
        int z = 0;
        Column column;
    };
    static thread_local std::array<Entry, 1024> remembered;
    Entry& entry = remembered[static_cast<std::size_t>((x & 31) + 32 * (z & 31))];
    if (entry.owner != modelId || entry.x != x || entry.z != z) {
        entry.column = {};
        terrainClimate(x, z, entry.column.climate);
        entry.column.shape = shape(entry.column.climate, x, z);
        entry.owner = modelId;
        entry.x = x;
        entry.z = z;
    }
    return entry.column;
}

ColumnShape TerrainModel::shape(int x, int z) const noexcept
{
    return column(x, z).shape;
}

ColumnShape TerrainModel::shape(const Climate& climate, int x, int z) const noexcept
{
    const Shaping shaped = shaping(climate);
    float jag = 0.0f;
    if (shaped.jaggedness > 0.001f) {
        const float noise = static_cast<float>(jagged.sample(x, z));
        jag = shaped.jaggedness * (noise < 0.0f ? 0.5f * noise : noise);
    }
    ColumnShape result;
    result.bias = shaped.offset - kOffsetBias + jag;
    result.factor = shaped.factor;
    result.height =
        std::clamp(kGradientMiddle + kGradientRange * result.bias, static_cast<float>(WorldMinY) + 6.0f, static_cast<float>(kTerrainTopY));
    return result;
}

float TerrainModel::density(const ColumnShape& shape, int x, int y, int z) const noexcept
{
    const float gradient = std::clamp((kGradientMiddle - static_cast<float>(y)) / kGradientRange, -1.5f, 1.5f);
    const float scaled = (gradient + shape.bias) * shape.factor;
    float value = scaled < 0.0f ? scaled : 4.0f * scaled;

    if (value < kNoiseMax) {
        const float fadeEnd = noiseFadeEnd(shape.factor);
        const float weight = 1.0f - smooth(static_cast<float>(y) - shape.height, 0.35f * fadeEnd, fadeEnd);
        if (weight > 0.0f)
            value += weight * kNoiseScale * std::clamp(static_cast<float>(relief.sample(x, y, z, 1.4)), -kNoiseLimit, kNoiseLimit);
    }
    value -= 8.0f * smooth(static_cast<float>(y), 272.0f, 312.0f);
    return value;
}

int TerrainModel::ceilingOf(const ColumnShape& shape) noexcept
{
    const float reach = std::min(kGradientRange * kNoiseMax / shape.factor, noiseFadeEnd(shape.factor));
    return std::min(kTerrainTopY, static_cast<int>(std::ceil(shape.height + reach)) + 1);
}

int TerrainModel::topSolid(int x, int z) const noexcept
{
    const int cellX = floorDiv(x, kDensityCell) * kDensityCell;
    const int cellZ = floorDiv(z, kDensityCell) * kDensityCell;
    const float fx = static_cast<float>(x - cellX) / static_cast<float>(kDensityCell);
    const float fz = static_cast<float>(z - cellZ) / static_cast<float>(kDensityCell);

    struct Corner {
        ColumnShape shape;
        int x;
        int z;
        float weight;
    };
    std::array<Corner, 4> corners;
    int count = 0;
    const auto add = [&](int cornerX, int cornerZ, float weight) {
        if (weight > 0.0f)
            corners[static_cast<std::size_t>(count++)] = { shape(cornerX, cornerZ), cornerX, cornerZ, weight };
    };
    add(cellX, cellZ, (1.0f - fx) * (1.0f - fz));
    add(cellX + kDensityCell, cellZ, fx * (1.0f - fz));
    add(cellX, cellZ + kDensityCell, (1.0f - fx) * fz);
    add(cellX + kDensityCell, cellZ + kDensityCell, fx * fz);

    int ceiling = WorldMinY;
    for (int i = 0; i < count; ++i)
        ceiling = std::max(ceiling, ceilingOf(corners[static_cast<std::size_t>(i)].shape));

    const auto levelDensity = [&](int level) {
        float sum = 0.0f;
        for (int i = 0; i < count; ++i) {
            const Corner& corner = corners[static_cast<std::size_t>(i)];
            sum += corner.weight * density(corner.shape, corner.x, level * kDensityCell, corner.z);
        }
        return sum;
    };

    const int bottomLevel = floorDiv(WorldMinY, kDensityCell);
    int topLevel = floorDiv(ceiling, kDensityCell) + 1;
    float upper = levelDensity(topLevel);
    for (int level = topLevel - 1; level >= bottomLevel; --level) {
        const float lower = levelDensity(level);
        for (int step = kDensityCell - 1; step >= 0; --step) {
            const float t = static_cast<float>(step) / static_cast<float>(kDensityCell);
            if (mix(lower, upper, t) > 0.0f)
                return level * kDensityCell + step;
        }
        upper = lower;
    }
    return WorldMinY - 1;
}
}
