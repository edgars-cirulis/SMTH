#include "Terrain.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace Engine::Voxel {
namespace {

// Blocks of height per unit of density: the smaller it is, the steeper the cliffs.
constexpr float kSlope = 14.0f;
// How far above the surface the 3D noise fades out, so nothing floats high in the sky.
constexpr float kFadeStart = 5.0f;
constexpr float kFadeEnd = 15.0f;
// Below this roughness the 3D noise is left out; the detail noise is enough there.
constexpr float kMinRoughness = 0.05f;
constexpr float kReliefLimit = 1.15f;

std::uint64_t subSeed(std::uint32_t seed, std::uint32_t tag) noexcept
{
    return (static_cast<std::uint64_t>(mixBits(seed ^ (tag * 0x9e3779b9u))) << 32) | mixBits(seed + tag * 0x85ebca6bu + 0x165667b1u);
}

// Smooth 0 to 1 from `from` to `to`. Either order works, so a falling edge is written
// the same way as a rising one.
float smooth(float value, float from, float to) noexcept
{
    const float t = std::clamp((value - from) / (to - from), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float mix(float a, float b, float t) noexcept
{
    return a + (b - a) * t;
}

// Height of the land before the mountains and hills, by how far from the sea it is.
float baseHeight(float continentalness) noexcept
{
    static constexpr std::array<std::pair<float, float>, 10> kPoints{ {
        { -1.20f, 22.0f },
        { -0.80f, 30.0f },
        { -0.46f, 40.0f },
        { -0.22f, 53.0f },
        { -0.11f, 61.0f },
        { -0.02f, 65.0f },
        { 0.15f, 70.0f },
        { 0.40f, 74.0f },
        { 0.70f, 80.0f },
        { 1.20f, 90.0f },
    } };
    if (continentalness <= kPoints.front().first)
        return kPoints.front().second;
    for (std::size_t i = 1; i < kPoints.size(); ++i) {
        if (continentalness <= kPoints[i].first) {
            const float t = (continentalness - kPoints[i - 1].first) / (kPoints[i].first - kPoints[i - 1].first);
            return mix(kPoints[i - 1].second, kPoints[i].second, t);
        }
    }
    return kPoints.back().second;
}

}  // namespace

TerrainModel::TerrainModel(std::uint32_t seed, int seaLevel)
    : worldSeed(seed)
    , sea(seaLevel)
    , continentalness(subSeed(seed, 1), 5, 1500.0, 2.7)
    , erosion(subSeed(seed, 2), 4, 950.0, 2.7)
    , weirdness(subSeed(seed, 3), 3, 560.0, 2.7)
    , temperature(subSeed(seed, 4), 4, 1500.0, 2.7)
    , humidity(subSeed(seed, 5), 4, 1300.0, 2.7)
    , hills(subSeed(seed, 6), 3, 140.0, 2.2)
    , detail(subSeed(seed, 7), 2, 26.0, 2.2)
    , relief(subSeed(seed, 8), 4, 64.0, 2.4)
    , patch(subSeed(seed, 9), 2, 22.0, 2.4)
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
    // A little bias towards land: a world that is mostly sea is no fun to walk in.
    climate.continentalness = static_cast<float>(std::clamp(continentalness.sample(x, z) + 0.10, -1.2, 1.2));
    climate.erosion = static_cast<float>(std::clamp(erosion.sample(x, z), -1.2, 1.2));
    climate.weirdness = static_cast<float>(std::clamp(weirdness.sample(x, z), -1.2, 1.2));
    climate.peaksValleys = 1.0f - 3.0f * std::fabs(std::fabs(climate.weirdness) - 2.0f / 3.0f);
}

void TerrainModel::biomeClimate(int x, int z, Climate& climate) const noexcept
{
    climate.temperature = static_cast<float>(std::clamp(temperature.sample(x, z), -1.2, 1.2));
    climate.humidity = static_cast<float>(std::clamp(humidity.sample(x, z), -1.2, 1.2));
}

Climate TerrainModel::climate(int x, int z) const noexcept
{
    Climate result;
    terrainClimate(x, z, result);
    biomeClimate(x, z, result);
    return result;
}

ColumnShape TerrainModel::shape(int x, int z) const noexcept
{
    Climate climate;
    terrainClimate(x, z, climate);
    return shape(climate, x, z);
}

ColumnShape TerrainModel::shape(const Climate& climate, int x, int z) const noexcept
{
    const float c = climate.continentalness;
    const float peaks = std::max(climate.peaksValleys, 0.0f);

    ColumnShape result;
    result.inland = smooth(c, -0.04f, 0.42f);
    result.rugged = smooth(climate.erosion, 0.32f, -0.50f);

    // Mountains are tall where the land is far from the sea, the erosion is low and the
    // weirdness is at a peak; the peaks line up along the ridges of the weirdness noise.
    // Between the peaks the weirdness is low and the ground falls into valleys.
    const float peakShape = std::pow(peaks, 1.3f);
    const float valley = smooth(-climate.peaksValleys, 0.15f, 0.85f);
    const float mountain =
        result.rugged * result.inland * (0.06f + 0.94f * peakShape) * 150.0f - result.rugged * result.inland * valley * 16.0f;
    const float hillAmplitude = mix(1.5f, 11.0f, result.rugged) * mix(0.55f, 1.0f, result.inland);
    float height = baseHeight(c) + mountain;
    height += static_cast<float>(hills.sample(x, z)) * hillAmplitude;
    height += static_cast<float>(detail.sample(x, z)) * (0.6f + 1.8f * result.rugged);

    // Rivers follow the valleys of the weirdness noise, inland only.
    // Rivers follow the valleys of the weirdness noise, inland only: first the ground sinks to a
    // flat floor just above the sea, then a narrow channel is cut below it.
    const float riverLand = smooth(c, -0.16f, -0.04f);
    const float banks = smooth(climate.peaksValleys, -0.50f, -0.86f) * riverLand;
    result.river = smooth(climate.peaksValleys, -0.86f, -0.97f) * riverLand;
    const float bankLevel = static_cast<float>(sea) + 3.0f + static_cast<float>(detail.sample(x, z)) * 1.5f;
    const float channelLevel = static_cast<float>(sea) - 4.0f + static_cast<float>(detail.sample(x, z)) * 1.2f;
    height = mix(height, std::min(height, bankLevel), banks);
    height = mix(height, std::min(height, channelLevel), result.river);

    result.height = std::clamp(height, static_cast<float>(WorldMinY) + 6.0f, 228.0f);
    result.roughness = (0.035f + 0.80f * result.rugged * result.inland * (0.25f + 0.75f * peakShape)) * (1.0f - banks);
    return result;
}

float TerrainModel::density(const ColumnShape& shape, int x, int y, int z) const noexcept
{
    float value = (shape.height - static_cast<float>(y)) / kSlope;
    if (shape.roughness >= kMinRoughness) {
        const float above = static_cast<float>(y) - shape.height;
        const float fade = 1.0f - smooth(above, kFadeStart, kFadeEnd);
        // Far below the surface the ground is solid whatever the noise says.
        if (fade > 0.0f && value < shape.roughness * kReliefLimit) {
            const float noise = std::clamp(static_cast<float>(relief.sample(x, y, z, 1.35)), -kReliefLimit, kReliefLimit);
            value += shape.roughness * noise * fade;
        }
    }
    return value;
}

int TerrainModel::ceilingOf(const ColumnShape& shape) noexcept
{
    const float reach = std::min(kFadeEnd, kSlope * shape.roughness * kReliefLimit);
    return std::min(kTerrainTopY, static_cast<int>(std::ceil(shape.height + reach)) + 1);
}

int TerrainModel::topSolid(int x, int z) const noexcept
{
    const int cellX = floorDiv(x, kDensityCell) * kDensityCell;
    const int cellZ = floorDiv(z, kDensityCell) * kDensityCell;
    const float fx = static_cast<float>(x - cellX) / static_cast<float>(kDensityCell);
    const float fz = static_cast<float>(z - cellZ) / static_cast<float>(kDensityCell);

    // Only the corners with a weight are needed; on the lattice that is a single one.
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

}  // namespace Engine::Voxel
