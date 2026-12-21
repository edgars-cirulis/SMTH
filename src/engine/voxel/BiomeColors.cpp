#include "BiomeColors.hpp"

#include <algorithm>
#include <cmath>

namespace Engine::Voxel {
namespace {
using Rgb = std::array<float, 3>;

Rgb mix(const Rgb& a, const Rgb& b, float t) noexcept
{
    return { a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t };
}

Rgb scale(const Rgb& a, const Rgb& b) noexcept
{
    return { a[0] * b[0], a[1] * b[1], a[2] * b[2] };
}

constexpr Rgb kPlants[3][3] = {
    { { 0.86f, 0.98f, 1.15f }, { 0.82f, 0.97f, 1.12f }, { 0.78f, 0.95f, 1.08f } },
    { { 1.12f, 1.00f, 0.85f }, { 1.00f, 1.00f, 1.00f }, { 0.90f, 1.03f, 0.92f } },
    { { 1.55f, 0.98f, 0.85f }, { 1.05f, 1.05f, 0.65f }, { 0.66f, 1.10f, 0.72f } },
};

Rgb plantsOfClimate(float temperature, float humidity) noexcept
{
    const float w = std::clamp(temperature / 0.55f, -1.0f, 1.0f) + 1.0f;
    const float v = std::clamp(humidity / 0.45f, -1.0f, 1.0f) + 1.0f;
    const int row = std::min(static_cast<int>(w), 1);
    const int col = std::min(static_cast<int>(v), 1);
    const float fw = w - static_cast<float>(row);
    const float fv = v - static_cast<float>(col);
    const Rgb low = mix(kPlants[row][col], kPlants[row][col + 1], fv);
    const Rgb high = mix(kPlants[row + 1][col], kPlants[row + 1][col + 1], fv);
    return mix(low, high, fw);
}

struct BiomeColor {
    Rgb plants;
    Rgb water;
};

BiomeColor colorOf(Biome biome) noexcept
{
    switch (biome) {
        case Biome::Swamp:
            return { { 0.82f, 0.80f, 0.68f }, { 2.10f, 0.80f, 0.50f } };
        case Biome::DarkForest:
            return { { 0.86f, 0.90f, 0.82f }, { 1.0f, 1.0f, 1.0f } };
        case Biome::Jungle:
            return { { 0.94f, 1.07f, 0.88f }, { 0.90f, 1.05f, 1.00f } };
        case Biome::Meadow:
            return { { 1.05f, 1.06f, 0.95f }, { 0.55f, 0.75f, 1.30f } };
        case Biome::CherryGrove:
            return { { 1.10f, 1.04f, 0.96f }, { 0.95f, 1.00f, 1.10f } };
        case Biome::Badlands:
            return { { 1.10f, 0.92f, 0.78f }, { 1.0f, 1.0f, 1.0f } };
        case Biome::Savanna:
            return { { 1.06f, 0.98f, 0.90f }, { 1.0f, 1.0f, 1.0f } };
        case Biome::Taiga:
        case Biome::SnowyTaiga:
            return { { 0.95f, 1.00f, 0.98f }, { 0.95f, 0.95f, 1.10f } };
        case Biome::WarmOcean:
            return { { 1.0f, 1.0f, 1.0f }, { 0.60f, 1.25f, 1.40f } };
        case Biome::ColdOcean:
            return { { 1.0f, 1.0f, 1.0f }, { 0.90f, 0.85f, 1.15f } };
        case Biome::FrozenOcean:
        case Biome::FrozenRiver:
            return { { 1.0f, 1.0f, 1.0f }, { 0.95f, 0.75f, 1.25f } };
        case Biome::DeepOcean:
            return { { 1.0f, 1.0f, 1.0f }, { 0.90f, 0.90f, 1.05f } };
        default:
            return { { 1.0f, 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f } };
    }
}
}

BiomeTint biomeTint(const Climate& climate, Biome biome) noexcept
{
    const BiomeColor color = colorOf(biome);
    BiomeTint tint;
    tint.vegetation = scale(plantsOfClimate(climate.temperature, climate.humidity), color.plants);
    tint.water = color.water;
    return tint;
}

BiomeTint cellTint(const TerrainModel& terrain, int x, int z)
{
    const Climate climate = terrain.cellClimate(x, z);
    return biomeTint(climate, biomeOfClimate(climate));
}
}
