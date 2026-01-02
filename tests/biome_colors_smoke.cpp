#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/voxel/BiomeColors.hpp"
#include "engine/voxel/WorldGenerator.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <iostream>

using namespace Engine::Voxel;

namespace {
Climate climateOf(float temperature, float humidity)
{
    Climate climate;
    climate.temperature = temperature;
    climate.humidity = humidity;
    return climate;
}

float distance(const std::array<float, 3>& a, const std::array<float, 3>& b)
{
    return std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
}
}

int main()
{
    const BiomeTint temperate = biomeTint(climateOf(0.0f, 0.0f), Biome::Plains);
    for (const float factor : temperate.vegetation)
        assert(std::fabs(factor - 1.0f) < 0.02f);
    for (const float factor : temperate.water)
        assert(std::fabs(factor - 1.0f) < 0.02f);

    const BiomeTint hotDry = biomeTint(climateOf(0.6f, -0.5f), Biome::Desert);
    const BiomeTint hotWet = biomeTint(climateOf(0.6f, 0.5f), Biome::Jungle);
    const BiomeTint cold = biomeTint(climateOf(-0.6f, 0.0f), Biome::Taiga);
    assert(hotDry.vegetation[0] > cold.vegetation[0]);
    assert(hotDry.vegetation[2] < cold.vegetation[2]);
    assert(hotWet.vegetation[1] > hotWet.vegetation[0]);
    assert(hotWet.vegetation[0] < 1.0f);

    const BiomeTint swamp = biomeTint(climateOf(0.0f, 0.3f), Biome::Swamp);
    assert(swamp.vegetation[1] < temperate.vegetation[1]);
    assert(swamp.water[0] > 1.5f && swamp.water[2] < 0.7f);
    const BiomeTint warmSea = biomeTint(climateOf(0.6f, 0.0f), Biome::WarmOcean);
    assert(warmSea.water[2] > warmSea.water[0] + 0.5f);

    for (float t = -0.8f; t < 0.8f; t += 0.01f) {
        const BiomeTint a = biomeTint(climateOf(t, 0.1f), Biome::Plains);
        const BiomeTint b = biomeTint(climateOf(t + 0.01f, 0.1f), Biome::Plains);
        assert(distance(a.vegetation, b.vegetation) < 0.03f);
    }

    OverworldConfig config;
    config.seed = 36;
    const TerrainModel& terrain = terrainModel(config);
    float lowest = 10.0f;
    float highest = 0.0f;
    float spread = 0.0f;
    const BiomeTint home = cellTint(terrain, 0, 0);
    for (int z = -2000; z <= 2000; z += 40) {
        for (int x = -2000; x <= 2000; x += 40) {
            const BiomeTint tint = cellTint(terrain, x, z);
            for (const float factor : tint.vegetation) {
                lowest = std::min(lowest, factor);
                highest = std::max(highest, factor);
            }
            for (const float factor : tint.water) {
                lowest = std::min(lowest, factor);
                highest = std::max(highest, factor);
            }
            spread = std::max(spread, distance(tint.vegetation, home.vegetation));
        }
    }
    assert(lowest > 0.3f);
    assert(highest < kTintScale);
    assert(spread > 0.3f);

    std::cout << "biome_colors_smoke passed\n";
    return 0;
}
