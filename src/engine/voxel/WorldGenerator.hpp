#pragma once

#include "Biomes.hpp"
#include "VoxelWorld.hpp"

#include <cstdint>
#include <optional>
#include <vector>

namespace Engine::Voxel {
inline constexpr std::uint32_t kDefaultWorldSeed = 36u;

inline constexpr std::uint32_t kGeneratorVersion = 5;

struct TreeClearing {
    int minX = 0;
    int minZ = 0;
    int maxX = 0;
    int maxZ = 0;
};

struct SitePoint {
    int x = 0;
    int z = 0;
    int groundY = 0;
    friend bool operator==(const SitePoint&, const SitePoint&) = default;
};

struct OverworldConfig {
    std::uint32_t seed = kDefaultWorldSeed;
    int seaLevel = 63;
    bool generateTrees = true;
    bool generateRocks = true;
    bool generatePlants = true;
    bool generateCaves = true;
    bool generateOres = true;
    bool generateVillages = true;
    bool generatePonds = true;
    bool grandCrypt = false;
    bool woodedSpawn = false;
    bool waystones = false;
    std::optional<SitePoint> firstWaystone;
    std::vector<TreeClearing> treeClearings;
};

struct WorldGenerationStats {
    std::size_t chunksCreated = 0;
    std::size_t blocksWritten = 0;
    std::size_t treesCreated = 0;
    std::size_t plantsCreated = 0;
    std::size_t rockBlocks = 0;
    std::size_t oreBlocks = 0;
    std::size_t caveBlocks = 0;
    std::size_t villagePieces = 0;
    std::size_t waystones = 0;

    WorldGenerationStats& operator+=(const WorldGenerationStats& other)
    {
        chunksCreated += other.chunksCreated;
        blocksWritten += other.blocksWritten;
        treesCreated += other.treesCreated;
        plantsCreated += other.plantsCreated;
        rockBlocks += other.rockBlocks;
        oreBlocks += other.oreBlocks;
        caveBlocks += other.caveBlocks;
        villagePieces += other.villagePieces;
        waystones += other.waystones;
        return *this;
    }
};

const TerrainModel& terrainModel(const OverworldConfig& config);

struct SurfaceSample {
    int height = 0;
    BlockId top = 0;
    bool flooded = false;
    Biome biome = Biome::Plains;
};
SurfaceSample sampleSurface(const OverworldConfig& config, int x, int z);

struct SpawnSite {
    int x = 0;
    int z = 0;
};
SpawnSite findSpawnSite(const OverworldConfig& config);

WorldGenerationStats generateColumn(VoxelWorld& world, const OverworldConfig& config, int chunkX, int chunkZ);
}
