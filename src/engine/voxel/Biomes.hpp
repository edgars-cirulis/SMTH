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
    std::uint8_t r, g, b;  // For maps.
};
const BiomeInfo& biomeInfo(Biome biome) noexcept;

// What stands on the ground of a biome. Cacti and ice spikes are trees to the generator.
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
    TreeKind kinds[3]{};       // Chosen between by the tree's own random bits.
    std::uint8_t percent = 0;  // Chance that a 4 x 4 cell has a tree.
};
Vegetation vegetationOf(Biome biome) noexcept;

// What a column is made of, from the top down.
struct ColumnInfo {
    Climate climate;
    ColumnShape shape;
    int top = 0;         // Highest solid block.
    float slope = 0.0f;  // Blocks of height per block of distance.
    Biome biome = Biome::Plains;
    bool flooded = false;  // Water over the top block.
    BlockId topBlock = Blocks::Grass;
    BlockId fillerBlock = Blocks::Dirt;  // Under the top block.
    int fillerDepth = 3;                 // Blocks of filler, the top one not counted.
    BlockId baseBlock = Blocks::Stone;   // Under the filler, down to `baseDepth` more blocks.
    int baseDepth = 0;
    bool banded = false;  // Badlands: terracotta layers instead of filler and base.
    bool iceCap = false;  // A frozen water surface: the top water block is ice.
};

// Works out the biome and the surface of the column at (x, z) whose highest solid
// block is `top`. Pure: the same inputs give the same column.
ColumnInfo describeColumn(const TerrainModel& terrain, int x, int z, int top);
// As above, with the top found from the density.
ColumnInfo describeColumn(const TerrainModel& terrain, int x, int z);

// The terracotta layer at height y of a badlands column.
BlockId badlandsBand(const TerrainModel& terrain, int x, int y, int z) noexcept;

}  // namespace Engine::Voxel
