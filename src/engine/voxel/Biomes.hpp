#pragma once

#include "Blocks.hpp"
#include "Terrain.hpp"

#include <cstdint>

namespace Engine::Voxel {
enum class Biome : std::uint8_t {
    Plains,
    Meadow,
    Forest,
    BirchForest,
    DarkForest,
    Taiga,
    SnowyTaiga,
    SnowyPlains,
    IceSpikes,
    Desert,
    Savanna,
    Badlands,
    Jungle,
    Swamp,
    WindsweptHills,
    Beach,
    SnowyBeach,
    StonyShore,
    River,
    FrozenRiver,
    Ocean,
    ColdOcean,
    WarmOcean,
    FrozenOcean,
    DeepOcean,
    Grove,
    CherryGrove,
    SnowySlopes,
    JaggedPeaks,
    FrozenPeaks,
    StonyPeaks,
    Count,
};

struct BiomeInfo {
    const char* name;
    std::uint8_t r, g, b;
};
const BiomeInfo& biomeInfo(Biome biome) noexcept;

struct Climate;
Biome biomeOfClimate(const Climate& climate) noexcept;

enum class Precipitation : std::uint8_t { Rain, Snow, None };
Precipitation precipitationOf(Biome biome) noexcept;

enum class TreeKind : std::uint8_t {
    None,
    Oak,
    FancyOak,
    Birch,
    Spruce,
    TallSpruce,
    DarkOak,
    Acacia,
    Jungle,
    JungleGiant,
    Cherry,
    Cactus,
    IceSpike,
    Boulder,
};

struct Vegetation {
    TreeKind kinds[3]{};
    std::uint8_t percent = 0;
};
Vegetation vegetationOf(Biome biome) noexcept;

struct ColumnInfo {
    Climate climate;
    ColumnShape shape;
    int top = 0;
    float slope = 0.0f;
    Biome biome = Biome::Plains;
    bool flooded = false;
    BlockId topBlock = Blocks::Grass;
    BlockId fillerBlock = Blocks::Dirt;
    int fillerDepth = 3;
    BlockId baseBlock = Blocks::Stone;
    int baseDepth = 0;
    bool banded = false;
    bool iceCap = false;
};

ColumnInfo describeColumn(const TerrainModel& terrain, int x, int z, int top);
ColumnInfo describeColumn(const TerrainModel& terrain, int x, int z);

BlockId badlandsBand(const TerrainModel& terrain, int x, int y, int z) noexcept;
}
