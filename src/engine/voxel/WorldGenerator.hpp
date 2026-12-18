#pragma once

#include "Biomes.hpp"
#include "VoxelWorld.hpp"

#include <cstdint>
#include <vector>

namespace Engine::Voxel {

inline constexpr std::uint32_t kDefaultWorldSeed = 36u;

// Bump when the generator changes what it makes from the same seed. A save made for
// an older generator holds edits in terrain that no longer exists.
inline constexpr std::uint32_t kGeneratorVersion = 2;

// A rectangle of the world, in blocks and inclusive, where no tree may grow or reach into.
struct TreeClearing {
    int minX = 0;
    int minZ = 0;
    int maxX = 0;
    int maxZ = 0;
};

struct OverworldConfig {
    std::uint32_t seed = kDefaultWorldSeed;
    // Terrain below this level is flooded: the top of the water is at this height.
    int seaLevel = 63;
    bool generateTrees = true;
    bool generateCaves = true;
    bool generateOres = true;
    // Built areas, such as the starting crypt, that trees keep away from. The same list must be
    // used for every column of a world, or the trees on the border of an area are cut in two.
    std::vector<TreeClearing> treeClearings;
};

struct WorldGenerationStats {
    std::size_t chunksCreated = 0;
    std::size_t blocksWritten = 0;
    std::size_t treesCreated = 0;
    std::size_t oreBlocks = 0;
    std::size_t caveBlocks = 0;

    WorldGenerationStats& operator+=(const WorldGenerationStats& other)
    {
        chunksCreated += other.chunksCreated;
        blocksWritten += other.blocksWritten;
        treesCreated += other.treesCreated;
        oreBlocks += other.oreBlocks;
        caveBlocks += other.caveBlocks;
        return *this;
    }
};

// The model of the terrain of a config. It is built on first use and kept per thread.
const TerrainModel& terrainModel(const OverworldConfig& config);

// What the terrain looks like from above at one column, worked out from the noise
// alone. Trees, structures and edits are not part of it; neither are caves, except
// that generateColumn() may open one through the top. The top block is what
// generateColumn() puts there.
struct SurfaceSample {
    int height = 0;        // Y of the highest block, which is ice on a frozen lake.
    BlockId top = 0;       // The block there.
    bool flooded = false;  // Water covers it: the top of the water is at config.seaLevel.
    Biome biome = Biome::Plains;
};
SurfaceSample sampleSurface(const OverworldConfig& config, int x, int z);

// A place to start: dry, level, clear of cliffs, as near to (0, 0) as such ground is.
struct SpawnSite {
    int x = 0;
    int z = 0;
};
SpawnSite findSpawnSite(const OverworldConfig& config);

// Generates one 16x16 column of terrain, caves, ores and vegetation. The result
// depends only on the config and the column, and trees that reach over the border
// are cut off by it and finished by the neighbour, so columns can be generated in
// any order. Only the sections that hold blocks, and those below them, are created.
WorldGenerationStats generateColumn(VoxelWorld& world, const OverworldConfig& config, int chunkX, int chunkZ);

}  // namespace Engine::Voxel
