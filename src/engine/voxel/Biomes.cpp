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
    float frozen = -0.45f;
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

int erosionLevel(float erosion) noexcept
{
    return erosion < -0.78f
               ? 0
               : (erosion < -0.375f ? 1
                                    : (erosion < -0.2225f ? 2 : (erosion < 0.05f ? 3 : (erosion < 0.45f ? 4 : (erosion < 0.55f ? 5 : 6)))));
}

Biome middleBiome(int t, int h, float weirdness) noexcept
{
    using B = Biome;
    static constexpr std::array<std::array<Biome, 5>, 5> kMiddle{ {
        { { B::SnowyPlains, B::SnowyPlains, B::SnowyPlains, B::SnowyTaiga, B::Taiga } },
        { { B::Plains, B::Plains, B::Forest, B::Taiga, B::Taiga } },
        { { B::Plains, B::Plains, B::Forest, B::BirchForest, B::DarkForest } },
        { { B::Savanna, B::Savanna, B::Forest, B::Jungle, B::Jungle } },
        { { B::Desert, B::Desert, B::Desert, B::Desert, B::Desert } },
    } };
    if (weirdness > 0.0f && t == 0 && h == 0)
        return B::IceSpikes;
    return kMiddle[static_cast<std::size_t>(t)][static_cast<std::size_t>(h)];
}

Biome plateauBiome(int t, int h, float weirdness) noexcept
{
    using B = Biome;
    static constexpr std::array<std::array<Biome, 5>, 5> kPlateau{ {
        { { B::SnowyPlains, B::SnowyPlains, B::SnowyPlains, B::SnowyTaiga, B::SnowyTaiga } },
        { { B::Meadow, B::Meadow, B::Forest, B::Taiga, B::Taiga } },
        { { B::Meadow, B::Meadow, B::Meadow, B::Meadow, B::DarkForest } },
        { { B::Savanna, B::Savanna, B::Forest, B::Forest, B::Jungle } },
        { { B::Badlands, B::Badlands, B::Badlands, B::Badlands, B::Badlands } },
    } };
    const Biome biome = kPlateau[static_cast<std::size_t>(t)][static_cast<std::size_t>(h)];
    return (biome == B::Meadow && weirdness > 0.0f && t == 1) ? B::CherryGrove : biome;
}

Biome shatteredBiome(int t, int h) noexcept
{
    if (t <= 2)
        return Biome::WindsweptHills;
    if (t == 3)
        return h <= 1 ? Biome::Savanna : Biome::WindsweptHills;
    return Biome::Desert;
}

Biome slopeBiome(int t, int h, float weirdness) noexcept
{
    if (t >= 3)
        return plateauBiome(t, h, weirdness);
    return h <= 1 ? Biome::SnowySlopes : Biome::Grove;
}

Biome peakBiome(int t, float weirdness) noexcept
{
    if (t <= 2)
        return weirdness < 0.0f ? Biome::JaggedPeaks : Biome::FrozenPeaks;
    return t == 3 ? Biome::StonyPeaks : Biome::Badlands;
}

Biome oceanBiome(int t, bool deep) noexcept
{
    if (t == 0)
        return Biome::FrozenOcean;
    if (deep)
        return Biome::DeepOcean;
    return t == 1 ? Biome::ColdOcean : (t == 4 ? Biome::WarmOcean : Biome::Ocean);
}

Biome pickBiome(const Climate& climate) noexcept
{
    const int t = temperatureBand(climate.temperature);
    const int h = humidityBand(climate.humidity);
    const int e = erosionLevel(climate.erosion);
    const float c = climate.continentalness;
    const float pv = climate.peaksValleys;
    const float w = climate.weirdness;

    if (c < -0.19f)
        return oceanBiome(t, c < -0.455f);
    if (c < -0.11f) {
        if (pv < -0.85f)
            return t == 0 ? Biome::FrozenRiver : Biome::River;
        if (e <= 1)
            return Biome::StonyShore;
        if (e == 6 && t >= 1 && t <= 3 && h >= 3)
            return Biome::Swamp;
        return t == 0 ? Biome::SnowyBeach : Biome::Beach;
    }
    if (pv < -0.85f)
        return t == 0 ? Biome::FrozenRiver : Biome::River;

    const bool far = c > 0.30f;
    const bool near = c < 0.03f;
    const bool peaks = pv >= 0.70f;
    const bool high = pv >= 0.20f;
    const bool middle = pv >= -0.20f;

    switch (e) {
        case 0:
            if (near)
                return middleBiome(t, h, w);
            if (peaks && far)
                return peakBiome(t, w);
            if (high || middle)
                return slopeBiome(t, h, w);
            return t == 4 ? Biome::Badlands : middleBiome(t, h, w);
        case 1:
            if (near)
                return middleBiome(t, h, w);
            if (high || (middle && far))
                return slopeBiome(t, h, w);
            return t == 4 ? Biome::Badlands : middleBiome(t, h, w);
        case 2:
            if (high && !near)
                return plateauBiome(t, h, w);
            return middleBiome(t, h, w);
        case 3:
            if (high && !near)
                return shatteredBiome(t, h);
            return middleBiome(t, h, w);
        case 6:
            if (!high && t >= 1 && t <= 2 && h >= 3)
                return Biome::Swamp;
            return middleBiome(t, h, w);
        default:
            return middleBiome(t, h, w);
    }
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
            return patch > 0.45 ? Blocks::Gravel : (patch < -0.5 ? Blocks::Clay : Blocks::Sand);
    }
}

struct SurfaceContext {
    double patch = 0.0;
    double blend = 0.0;
    float altitude = 0.0f;
    float steep = 0.0f;
};

constexpr float kLevelSlope = 0.45f;

constexpr float kGrassLimit = 1.35f;

constexpr float kScreeSlope = 0.85f;

constexpr float kBankHeight = 1.3f;

void setSurface(ColumnInfo& info, BlockId block, int depth)
{
    info.topBlock = block;
    info.fillerBlock = block;
    info.fillerDepth = depth;
}

void landSurface(ColumnInfo& info, const SurfaceContext& ctx)
{
    const double patch = ctx.patch;
    const float steep = ctx.steep;
    const float altitude = ctx.altitude;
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
            info.topBlock = (steep < 1.0f && patch > -0.35) ? Blocks::RedSand : Blocks::Terracotta;
            info.fillerBlock = Blocks::RedSand;
            info.fillerDepth = steep < 1.0f ? 2 : 0;
            info.baseDepth = 28;
            break;
        case Biome::Jungle:
            info.topBlock = patch > 0.1 ? Blocks::Moss : Blocks::Grass;
            break;
        case Biome::Swamp:
            info.topBlock = patch > 0.2 ? Blocks::Mud : Blocks::Grass;
            break;
        case Biome::WindsweptHills:
            if (patch > 0.3)
                setSurface(info, Blocks::Stone, 2);
            else if (patch < -0.42)
                setSurface(info, Blocks::Gravel, 2);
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
            if (patch > 0.2)
                setSurface(info, Blocks::Gravel, 2);
            else
                setSurface(info, Blocks::Stone, 2);
            break;
        case Biome::Grove:
            if (steep > 1.7f)
                setSurface(info, Blocks::Stone, 2);
            else
                setSurface(info, Blocks::Snow, 2);
            break;
        case Biome::SnowySlopes:
            if (steep > 1.7f)
                setSurface(info, Blocks::Stone, 2);
            else
                setSurface(info, Blocks::Snow, 3);
            break;
        case Biome::JaggedPeaks: {
            const float snowLine = 104.0f + 10.0f * static_cast<float>(ctx.blend);
            if (altitude > snowLine && steep < 1.9f)
                setSurface(info, Blocks::Snow, 3);
            else if (altitude < snowLine - 26.0f && patch > 0.3)
                setSurface(info, Blocks::Gravel, 2);
            else
                setSurface(info, Blocks::Stone, 2);
            break;
        }
        case Biome::FrozenPeaks:
            if (steep > 2.0f)
                setSurface(info, Blocks::Stone, 2);
            else if (patch > 0.5)
                setSurface(info, Blocks::PackedIce, 3);
            else
                setSurface(info, Blocks::Snow, 3);
            break;
        case Biome::StonyPeaks:
            if (patch > 0.3 && altitude > 96.0f + 8.0f * static_cast<float>(ctx.blend))
                setSurface(info, Blocks::Calcite, 3);
            else if (patch < -0.5 && altitude < 100.0f)
                setSurface(info, Blocks::Gravel, 2);
            else
                setSurface(info, Blocks::Stone, 2);
            break;
        case Biome::Ocean:
        case Biome::WarmOcean:
            setSurface(info, Blocks::Sand, 3);
            break;
        case Biome::ColdOcean:
        case Biome::DeepOcean:
            setSurface(info, patch > -0.25 ? Blocks::Gravel : Blocks::Sand, 3);
            break;
        case Biome::FrozenOcean:
        case Biome::FrozenRiver:
            info.topBlock = Blocks::Snow;
            break;
        default:
            info.topBlock = Blocks::Grass;
            break;
    }
    const BlockId ground = info.topBlock;
    const bool soil = ground == Blocks::Grass || ground == Blocks::Dirt || ground == Blocks::DryGrass || ground == Blocks::Podzol ||
                      ground == Blocks::Moss;
    const bool bank = soil && altitude < kBankHeight && info.biome != Biome::Swamp;
    const bool scree = soil && !bank && steep > kScreeSlope && steep <= kGrassLimit && info.biome != Biome::Jungle;
    if (bank) {
        if (patch > 0.3)
            setSurface(info, Blocks::Gravel, 2);
        else if (patch < -0.55)
            setSurface(info, Blocks::Clay, 2);
        else
            setSurface(info, Blocks::Sand, 3);
    } else if (scree) {
        if (patch > 0.25)
            setSurface(info, Blocks::Gravel, 2);
        else if (patch < -0.4)
            setSurface(info, Blocks::CoarseDirt, 3);
    }
    const BlockId top = info.topBlock;
    if (steep > kGrassLimit && (top == Blocks::Grass || top == Blocks::Dirt || top == Blocks::DryGrass || top == Blocks::Podzol ||
                                top == Blocks::Moss || top == Blocks::Mud))
        setSurface(info, Blocks::Stone, 2);
}
}

Biome biomeOfClimate(const Climate& climate) noexcept
{
    return pickBiome(climate);
}

const BiomeInfo& biomeInfo(Biome biome) noexcept
{
    return kBiomes[static_cast<std::size_t>(biome)];
}

Precipitation precipitationOf(Biome biome) noexcept
{
    switch (biome) {
        case Biome::Desert:
        case Biome::Badlands:
        case Biome::Savanna:
            return Precipitation::None;
        case Biome::SnowyPlains:
        case Biome::IceSpikes:
        case Biome::SnowyTaiga:
        case Biome::SnowyBeach:
        case Biome::FrozenRiver:
        case Biome::FrozenOcean:
        case Biome::Grove:
        case Biome::SnowySlopes:
        case Biome::JaggedPeaks:
        case Biome::FrozenPeaks:
            return Precipitation::Snow;
        default:
            return Precipitation::Rain;
    }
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

namespace {
struct CellBiome {
    std::uint32_t seed = 0;
    int cellX = 0;
    int cellZ = 0;
    bool valid = false;
    Climate climate;
    Biome biome = Biome::Plains;
};

const CellBiome& cellBiome(const TerrainModel& terrain, int cellX, int cellZ)
{
    static thread_local std::array<CellBiome, 256> cache;
    CellBiome& entry = cache[static_cast<std::size_t>((cellX & 15) + 16 * (cellZ & 15))];
    if (!entry.valid || entry.seed != terrain.seed() || entry.cellX != cellX || entry.cellZ != cellZ) {
        entry.seed = terrain.seed();
        entry.cellX = cellX;
        entry.cellZ = cellZ;
        entry.climate = terrain.cellClimate(cellX * 4, cellZ * 4);
        entry.biome = pickBiome(entry.climate);
        entry.valid = true;
    }
    return entry;
}

constexpr float kFringeWobble = 7.0f;
constexpr float kFringeScatter = 2.5f;

const CellBiome& fringedCell(const TerrainModel& terrain, int x, int z)
{
    const double wobbleX = terrain.fringeNoise(x, z);
    const double wobbleZ = terrain.fringeNoise(z + 517.0, x - 209.0);
    const std::uint32_t hash = hashCoords(terrain.seed() ^ 0xf71a9eu, x, 0, z);
    const float scatterX = (unitFloat(hash) - 0.5f) * 2.0f * kFringeScatter;
    const float scatterZ = (unitFloat(hash >> 12 | hash << 20) - 0.5f) * 2.0f * kFringeScatter;
    const int lookX = x + static_cast<int>(std::lround(kFringeWobble * wobbleX + scatterX));
    const int lookZ = z + static_cast<int>(std::lround(kFringeWobble * wobbleZ + scatterZ));
    return cellBiome(terrain, floorDiv(lookX, 4), floorDiv(lookZ, 4));
}
}

ColumnInfo describeColumn(const TerrainModel& terrain, int x, int z, int top)
{
    ColumnInfo info;
    const CellBiome& cell = fringedCell(terrain, x, z);
    info.climate = cell.climate;
    info.biome = cell.biome;
    const TerrainModel::Column column = terrain.column(x, z);
    info.climate = column.climate;
    info.climate.temperature = cell.climate.temperature;
    info.climate.humidity = cell.climate.humidity;
    info.shape = column.shape;
    info.top = top;

    const auto gradient = [&](int reach) {
        const float hx = terrain.shape(x + reach, z).height - terrain.shape(x - reach, z).height;
        const float hz = terrain.shape(x, z + reach).height - terrain.shape(x, z - reach).height;
        return std::max(std::fabs(hx), std::fabs(hz)) / static_cast<float>(2 * reach);
    };
    info.slope = gradient(1);
    const bool level = info.slope < kLevelSlope && info.shape.height - static_cast<float>(terrain.seaLevel()) < 30.0f;
    const float wideSlope = level ? info.slope : gradient(4);

    const int sea = terrain.seaLevel();
    info.flooded = top + 1 < sea;
    const double patch = terrain.patchNoise(x, z);

    if (info.flooded) {
        info.topBlock = waterBed(info.biome, patch);
        info.fillerBlock = info.topBlock == Blocks::Mud ? Blocks::Mud : (info.topBlock == Blocks::Clay ? Blocks::Clay : info.topBlock);
        info.fillerDepth = 3;
        info.iceCap = info.climate.temperature < kBands.frozen;
    } else {
        SurfaceContext context;
        context.patch = patch;
        context.blend = level ? 0.0 : terrain.blendNoise(x, z);
        context.altitude = info.shape.height - static_cast<float>(sea);
        context.steep = std::max(info.slope, 1.1f * wideSlope) + 0.35f * static_cast<float>(context.blend);
        landSurface(info, context);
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
}
