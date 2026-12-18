#include "Biomes.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace Engine::Voxel {
namespace {

constexpr std::array<BiomeInfo, static_cast<std::size_t>(Biome::Count)> kBiomes{ {
    { "plains", 141, 179, 96 },
    { "meadow", 120, 190, 110 },
    { "forest", 5, 102, 33 },
    { "birch forest", 48, 116, 68 },
    { "dark forest", 40, 80, 24 },
    { "taiga", 11, 102, 89 },
    { "snowy taiga", 49, 85, 74 },
    { "snowy plains", 255, 255, 255 },
    { "ice spikes", 180, 220, 220 },
    { "desert", 250, 148, 24 },
    { "savanna", 189, 178, 95 },
    { "badlands", 217, 69, 21 },
    { "jungle", 83, 123, 9 },
    { "swamp", 7, 249, 178 },
    { "windswept hills", 96, 96, 96 },
    { "beach", 250, 222, 85 },
    { "snowy beach", 250, 240, 192 },
    { "stony shore", 162, 162, 132 },
    { "river", 0, 0, 255 },
    { "frozen river", 160, 160, 255 },
    { "ocean", 0, 0, 112 },
    { "cold ocean", 32, 32, 144 },
    { "warm ocean", 0, 0, 172 },
    { "frozen ocean", 112, 112, 214 },
    { "deep ocean", 0, 0, 48 },
    { "grove", 150, 200, 170 },
    { "cherry grove", 255, 150, 200 },
    { "snowy slopes", 200, 210, 230 },
    { "jagged peaks", 220, 220, 200 },
    { "frozen peaks", 160, 160, 255 },
    { "stony peaks", 124, 124, 100 },
} };

struct Bands {
    float frozen = -0.45f;  // Below this temperature, snow and ice.
    float cold = -0.15f;
    float warm = 0.20f;
    float hot = 0.55f;
};
constexpr Bands kBands{};

int temperatureBand(float t) noexcept
{
    return t < kBands.frozen ? 0 : (t < kBands.cold ? 1 : (t < kBands.warm ? 2 : (t < kBands.hot ? 3 : 4)));
}

int humidityBand(float h) noexcept
{
    return h < -0.35f ? 0 : (h < -0.10f ? 1 : (h < 0.10f ? 2 : (h < 0.30f ? 3 : 4)));
}

Biome landBiome(const Climate& climate, int altitude, float rare) noexcept
{
    const int t = temperatureBand(climate.temperature);
    const int h = humidityBand(climate.humidity);
    switch (t) {
        case 0:
            if (h >= 3)
                return Biome::SnowyTaiga;
            return (rare > 0.50f && h <= 2) ? Biome::IceSpikes : Biome::SnowyPlains;
        case 1:
            return h <= 1 ? Biome::Plains : Biome::Taiga;
        case 2:
            switch (h) {
                case 0:
                case 1:
                    return Biome::Plains;
                case 2:
                    return Biome::Forest;
                case 3:
                    return climate.weirdness > 0.20f ? Biome::DarkForest : Biome::BirchForest;
                default:
                    return (climate.erosion > 0.0f && altitude < 6) ? Biome::Swamp : Biome::DarkForest;
            }
        case 3:
            if (h <= 1)
                return Biome::Savanna;
            return h >= 4 ? Biome::Jungle : Biome::Forest;
        default:
            if (h <= 1)
                return Biome::Desert;
            if (h == 2)
                return Biome::Savanna;
            return Biome::Badlands;
    }
}

Biome oceanBiome(const Climate& climate, int top, int sea) noexcept
{
    const bool deep = climate.continentalness < -0.455f || top < sea - 30;
    if (climate.temperature < kBands.frozen)
        return Biome::FrozenOcean;
    if (deep)
        return Biome::DeepOcean;
    if (climate.temperature < kBands.cold)
        return Biome::ColdOcean;
    return climate.temperature > kBands.hot ? Biome::WarmOcean : Biome::Ocean;
}

Biome classify(const Climate& climate, const ColumnShape& shape, int top, int sea, bool flooded, float slope, float rare) noexcept
{
    const int altitude = top - sea;
    const float t = climate.temperature;

    if (flooded) {
        if (shape.river > 0.3f)
            return t < kBands.frozen ? Biome::FrozenRiver : Biome::River;
        if (climate.continentalness < -0.04f)
            return oceanBiome(climate, top, sea);
        // A lake inland takes the biome of the land around it.
    } else if (altitude <= 2 && climate.continentalness < 0.04f && shape.river < 0.3f) {
        if (climate.erosion < -0.30f || slope > 1.3f)
            return Biome::StonyShore;
        return t < kBands.frozen ? Biome::SnowyBeach : Biome::Beach;
    }

    // Mountains: far from the sea and high.
    if (altitude > 38 && shape.inland > 0.25f && !flooded) {
        if (altitude > 100) {
            if (t < kBands.frozen)
                return Biome::FrozenPeaks;
            return t < kBands.warm ? Biome::JaggedPeaks : Biome::StonyPeaks;
        }
        if (altitude > 62) {
            if (t < kBands.cold)
                return altitude > 85 ? Biome::SnowySlopes : Biome::Grove;
            if (t < kBands.hot)
                return climate.humidity > 0.0f && altitude < 85 ? Biome::CherryGrove : Biome::Meadow;
            return Biome::StonyPeaks;
        }
        if (climate.erosion < -0.25f)
            return Biome::WindsweptHills;
        return t < kBands.cold ? Biome::Grove : Biome::Meadow;
    }
    return landBiome(climate, altitude, rare);
}

BlockId waterBed(Biome biome, double patch) noexcept
{
    switch (biome) {
        case Biome::Ocean:
        case Biome::WarmOcean:
            return patch > 0.55 ? Blocks::Gravel : (patch < -0.6 ? Blocks::Clay : Blocks::Sand);
        case Biome::ColdOcean:
        case Biome::FrozenOcean:
        case Biome::DeepOcean:
            return patch > -0.25 ? Blocks::Gravel : Blocks::Sand;
        case Biome::River:
            return patch > 0.35 ? Blocks::Gravel : (patch < -0.45 ? Blocks::Clay : Blocks::Sand);
        case Biome::FrozenRiver:
            return patch > -0.2 ? Blocks::Gravel : Blocks::Sand;
        case Biome::Swamp:
            return Blocks::Mud;
        case Biome::Desert:
        case Biome::Badlands:
            return Blocks::Sand;
        default:
            // A lake inland.
            return patch > 0.45 ? Blocks::Gravel : (patch < -0.5 ? Blocks::Clay : Blocks::Sand);
    }
}

// The surface of a biome above the water.
void landSurface(ColumnInfo& info, double patch, int altitude)
{
    const float slope = info.slope;
    info.fillerBlock = Blocks::Dirt;
    info.fillerDepth = 3;
    switch (info.biome) {
        case Biome::Plains:
        case Biome::Meadow:
        case Biome::Forest:
        case Biome::BirchForest:
        case Biome::CherryGrove:
            info.topBlock = Blocks::Grass;
            break;
        case Biome::DarkForest:
            info.topBlock = patch > 0.25 ? Blocks::Podzol : Blocks::Grass;
            break;
        case Biome::Taiga:
            info.topBlock = patch > 0.15 ? Blocks::Podzol : Blocks::Grass;
            break;
        case Biome::SnowyTaiga:
            info.topBlock = Blocks::SnowyGrass;
            break;
        case Biome::SnowyPlains:
        case Biome::IceSpikes:
            info.topBlock = Blocks::Snow;
            break;
        case Biome::Desert:
            info.topBlock = Blocks::Sand;
            info.fillerBlock = Blocks::Sand;
            info.fillerDepth = 3;
            info.baseBlock = Blocks::Sandstone;
            info.baseDepth = 5;
            break;
        case Biome::Savanna:
            info.topBlock = patch > 0.55 ? Blocks::Grass : Blocks::DryGrass;
            break;
        case Biome::Badlands:
            info.banded = true;
            info.topBlock = (slope < 1.0f && patch > -0.35) ? Blocks::RedSand : Blocks::Terracotta;
            info.fillerBlock = Blocks::RedSand;
            info.fillerDepth = slope < 1.0f ? 2 : 0;
            info.baseDepth = 28;
            break;
        case Biome::Jungle:
            info.topBlock = patch > 0.1 ? Blocks::Moss : Blocks::Grass;
            break;
        case Biome::Swamp:
            info.topBlock = patch > 0.2 ? Blocks::Mud : Blocks::Grass;
            break;
        case Biome::WindsweptHills:
            info.topBlock = patch > 0.15 ? Blocks::Stone : (patch > -0.35 ? Blocks::Gravel : Blocks::Grass);
            if (info.topBlock != Blocks::Grass)
                info.fillerBlock = Blocks::Stone;
            break;
        case Biome::Beach:
            info.topBlock = Blocks::Sand;
            info.fillerBlock = Blocks::Sand;
            info.baseBlock = Blocks::Sandstone;
            info.baseDepth = 3;
            break;
        case Biome::SnowyBeach:
            info.topBlock = Blocks::Snow;
            info.fillerBlock = Blocks::Sand;
            break;
        case Biome::StonyShore:
            info.topBlock = patch > 0.2 ? Blocks::Gravel : Blocks::Stone;
            info.fillerBlock = Blocks::Stone;
            break;
        case Biome::Grove:
            info.topBlock = Blocks::Snow;
            break;
        case Biome::SnowySlopes:
            info.topBlock = slope > 1.7f ? Blocks::Stone : Blocks::Snow;
            info.fillerBlock = slope > 1.7f ? Blocks::Stone : Blocks::Snow;
            info.fillerDepth = 2;
            break;
        case Biome::JaggedPeaks:
            info.topBlock = (altitude > 108 && slope < 1.8f) ? Blocks::Snow : (patch > 0.5 ? Blocks::Gravel : Blocks::Stone);
            info.fillerBlock = Blocks::Stone;
            break;
        case Biome::FrozenPeaks:
            info.topBlock = slope > 2.0f ? Blocks::Stone : (patch > 0.55 ? Blocks::PackedIce : Blocks::Snow);
            info.fillerBlock = slope > 2.0f ? Blocks::Stone : Blocks::Snow;
            info.fillerDepth = 2;
            break;
        case Biome::StonyPeaks:
            info.topBlock = patch > 0.35 ? Blocks::Calcite : (patch < -0.5 ? Blocks::Gravel : Blocks::Stone);
            info.fillerBlock = Blocks::Stone;
            break;
        default:
            info.topBlock = Blocks::Grass;
            break;
    }
    // Grass does not grow on a cliff.
    if (slope > 2.2f && (info.topBlock == Blocks::Grass || info.topBlock == Blocks::Dirt || info.topBlock == Blocks::DryGrass ||
                         info.topBlock == Blocks::Podzol)) {
        info.topBlock = Blocks::Stone;
        info.fillerBlock = Blocks::Stone;
    }
}

}  // namespace

const BiomeInfo& biomeInfo(Biome biome) noexcept
{
    return kBiomes[static_cast<std::size_t>(biome)];
}

Vegetation vegetationOf(Biome biome) noexcept
{
    using T = TreeKind;
    switch (biome) {
        case Biome::Plains:
            return { { T::Oak, T::FancyOak, T::Oak }, 4 };
        case Biome::Meadow:
            return { { T::Oak, T::Birch, T::Oak }, 2 };
        case Biome::Forest:
            return { { T::Oak, T::Birch, T::FancyOak }, 40 };
        case Biome::BirchForest:
            return { { T::Birch, T::Birch, T::Birch }, 40 };
        case Biome::DarkForest:
            return { { T::DarkOak, T::DarkOak, T::FancyOak }, 52 };
        case Biome::Taiga:
            return { { T::Spruce, T::Spruce, T::TallSpruce }, 34 };
        case Biome::SnowyTaiga:
            return { { T::Spruce, T::Spruce, T::TallSpruce }, 28 };
        case Biome::SnowyPlains:
            return { { T::Spruce, T::Spruce, T::Spruce }, 2 };
        case Biome::IceSpikes:
            return { { T::IceSpike, T::IceSpike, T::IceSpike }, 5 };
        case Biome::Desert:
            return { { T::Cactus, T::Cactus, T::Cactus }, 4 };
        case Biome::Savanna:
            return { { T::Acacia, T::Acacia, T::Oak }, 7 };
        case Biome::Badlands:
            return { { T::Cactus, T::Cactus, T::Cactus }, 1 };
        case Biome::Jungle:
            return { { T::Jungle, T::Jungle, T::JungleGiant }, 70 };
        case Biome::Swamp:
            return { { T::Oak, T::Oak, T::FancyOak }, 20 };
        case Biome::WindsweptHills:
            return { { T::Spruce, T::Oak, T::Spruce }, 7 };
        case Biome::Grove:
            return { { T::Spruce, T::Spruce, T::TallSpruce }, 24 };
        case Biome::CherryGrove:
            return { { T::Cherry, T::Cherry, T::Cherry }, 22 };
        case Biome::SnowySlopes:
            return { { T::Spruce, T::Spruce, T::Spruce }, 1 };
        default:
            return {};
    }
}

ColumnInfo describeColumn(const TerrainModel& terrain, int x, int z, int top)
{
    ColumnInfo info;
    terrain.terrainClimate(x, z, info.climate);
    terrain.biomeClimate(x, z, info.climate);
    info.shape = terrain.shape(info.climate, x, z);
    info.top = top;

    // Steepness from the smooth height, so it is the same on both sides of a chunk border.
    const float hx = terrain.shape(x + 1, z).height - terrain.shape(x - 1, z).height;
    const float hz = terrain.shape(x, z + 1).height - terrain.shape(x, z - 1).height;
    info.slope = 0.5f * std::max(std::fabs(hx), std::fabs(hz));

    const int sea = terrain.seaLevel();
    info.flooded = top + 1 < sea;
    const double patch = terrain.patchNoise(x, z);
    const float rare = static_cast<float>(terrain.rarityNoise(x, z));
    info.biome = classify(info.climate, info.shape, top, sea, info.flooded, info.slope, rare);

    if (info.flooded) {
        info.topBlock = waterBed(info.biome, patch);
        info.fillerBlock = info.topBlock == Blocks::Mud ? Blocks::Mud : (info.topBlock == Blocks::Clay ? Blocks::Clay : info.topBlock);
        info.fillerDepth = 3;
        info.iceCap = info.climate.temperature < kBands.frozen;
    } else {
        landSurface(info, patch, top - sea);
    }
    return info;
}

ColumnInfo describeColumn(const TerrainModel& terrain, int x, int z)
{
    return describeColumn(terrain, x, z, terrain.topSolid(x, z));
}

BlockId badlandsBand(const TerrainModel& terrain, int x, int y, int z) noexcept
{
    const int band = floorDiv(y + static_cast<int>(std::lround(terrain.patchNoise(x, z) * 2.0)), 2);
    switch (hashCoords(terrain.seed(), band, 7, 0) % 12u) {
        case 3:
        case 4:
            return Blocks::TerracottaOrange;
        case 5:
            return Blocks::TerracottaYellow;
        case 6:
            return Blocks::TerracottaWhite;
        case 7:
            return Blocks::TerracottaRed;
        case 8:
            return Blocks::TerracottaBrown;
        default:
            return Blocks::Terracotta;
    }
}

}  // namespace Engine::Voxel
