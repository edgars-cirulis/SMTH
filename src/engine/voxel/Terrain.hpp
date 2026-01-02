#pragma once

#include "Noise.hpp"
#include "VoxelTypes.hpp"

#include <cstdint>

namespace Engine::Voxel {
struct Climate {
    float continentalness = 0.0f;
    float erosion = 0.0f;
    float weirdness = 0.0f;
    float peaksValleys = 0.0f;
    float temperature = 0.0f;
    float humidity = 0.0f;
};

struct ColumnShape {
    float height = 0.0f;
    float bias = 0.0f;
    float factor = 6.0f;
};

inline constexpr int kDensityCell = 4;
inline constexpr int kTerrainTopY = 287;

class TerrainModel {
   public:
    TerrainModel(std::uint32_t seed, int seaLevel);

    int seaLevel() const noexcept { return sea; }

    void terrainClimate(int x, int z, Climate& climate) const noexcept;
    void biomeClimate(int x, int z, Climate& climate) const noexcept;
    Climate climate(int x, int z) const noexcept;
    Climate cellClimate(int x, int z) const noexcept;

    ColumnShape shape(int x, int z) const noexcept;
    ColumnShape shape(const Climate& climate, int x, int z) const noexcept;
    struct Column {
        Climate climate;
        ColumnShape shape;
    };
    Column column(int x, int z) const noexcept;

    float density(const ColumnShape& shape, int x, int y, int z) const noexcept;
    static int ceilingOf(const ColumnShape& shape) noexcept;

    int topSolid(int x, int z) const noexcept;

    double patchNoise(int x, int z) const noexcept { return patch.sample(x, z); }
    double blendNoise(int x, int z) const noexcept { return blend.sample(x, z); }
    double fringeNoise(double x, double z) const noexcept { return fringe.sample(x, z); }
    double rarityNoise(int x, int z) const noexcept { return rarity.sample(x, z); }
    double entranceNoise(int x, int z) const noexcept { return entrance.sample(x, z); }
    double aquiferNoise(int x, int z) const noexcept { return aquifer.sample(x, z); }
    double cheeseNoise(double x, double y, double z) const noexcept { return cheese.sample(x, y, z, 1.6); }
    double tunnelNoiseA(double x, double y, double z) const noexcept { return tunnelA.sample(x, y, z, 1.2); }
    double tunnelNoiseB(double x, double y, double z) const noexcept { return tunnelB.sample(x, y, z, 1.2); }
    double noodleNoiseA(double x, double y, double z) const noexcept { return noodleA.sample(x, y, z, 1.2); }
    double noodleNoiseB(double x, double y, double z) const noexcept { return noodleB.sample(x, y, z, 1.2); }
    std::uint32_t seed() const noexcept { return worldSeed; }

   private:
    std::uint32_t worldSeed;
    int sea;
    std::uint64_t modelId;
    OctaveNoise continentalness;
    OctaveNoise erosion;
    OctaveNoise weirdness;
    OctaveNoise temperature;
    OctaveNoise humidity;
    OctaveNoise shift;
    FractalNoise jagged;
    FractalNoise relief;
    FractalNoise patch;
    FractalNoise blend;
    FractalNoise fringe;
    FractalNoise rarity;
    FractalNoise entrance;
    FractalNoise aquifer;
    FractalNoise cheese;
    FractalNoise tunnelA;
    FractalNoise tunnelB;
    FractalNoise noodleA;
    FractalNoise noodleB;
};
}
