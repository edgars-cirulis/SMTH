#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/voxel/BiomeTintField.hpp"
#include "engine/voxel/WorldGenerator.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <iostream>
#include <span>
#include <vector>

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

void testTintFieldUpdatesMatchAFullRepack()
{
    using Field = BiomeTintField;
    const OverworldConfig config{ .seed = 77 };
    const TerrainModel& terrain = terrainModel(config);
    Field field;
    std::vector<std::byte> image(Field::kImageBytes);
    std::vector<std::byte> expected(Field::kImageBytes);
    const std::span<std::byte, Field::kImageBytes> view(image);
    double x = 37.0;
    double z = -911.0;
    std::size_t updates = 0;
    const auto follow = [&] {
        const std::vector<Field::Region> changed = field.follow(terrain, x, z);
        for (const Field::Region& region : changed) {
            assert(region.x >= 0 && region.z >= 0 && region.x + region.width <= Field::kSize && region.z + region.depth <= Field::kSize);
            field.pack(view, region);
        }
        updates += !changed.empty();
        return changed;
    };
    assert(follow().size() == 1);
    assert(follow().empty());
    for (int step = 0; step < 360; ++step) {
        x += step < 200 ? 3.5 : -4.0;
        z += step % 50 < 25 ? 3.0 : -3.5;
        for (const Field::Region& region : follow())
            assert(region.width * region.depth <= 3 * Field::kSize);
    }
    x += 5000.0;
    assert(follow().size() == 1);
    x -= 24.0;
    while (!follow().empty()) {
    }
    assert(updates > 150);
    field.pack(std::span<std::byte, Field::kImageBytes>(expected), { 0, 0, Field::kSize, Field::kSize });
    assert(image == expected);

    Field fresh;
    fresh.follow(terrain, x, z);
    std::vector<std::byte> direct(Field::kImageBytes);
    fresh.pack(std::span<std::byte, Field::kImageBytes>(direct), { 0, 0, Field::kSize, Field::kSize });
    const auto texelAt = [](const std::vector<std::byte>& from, int blockX, int blockZ) {
        const std::size_t at = Field::offsetOf(0, floorMod(floorDiv(blockX, 4), Field::kSize), floorMod(floorDiv(blockZ, 4), Field::kSize));
        return std::array<std::byte, 3>{ from[at], from[at + 1], from[at + 2] };
    };
    for (int dz = -480; dz <= 480; dz += 4)
        for (int dx = -480; dx <= 480; dx += 4)
            assert(texelAt(image, int(x) + dx, int(z) + dz) == texelAt(direct, int(x) + dx, int(z) + dz));
}

int main()
{
    testTintFieldUpdatesMatchAFullRepack();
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
