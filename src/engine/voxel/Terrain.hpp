#pragma once

#include "Noise.hpp"
#include "VoxelTypes.hpp"

#include <cstdint>

namespace Engine::Voxel {

// The terrain is shaped the way Minecraft 1.18 and later do it: a handful of slow noise
// fields (the climate) decide how high the land is, how rough and what grows on it, and
// the surface is where a 3D density crosses zero, so cliffs can overhang.
//
//   continentalness  ocean (-1) to deep inland (1)
//   erosion          rugged (-1) to flat (1)
//   weirdness        folded into peaks and valleys; valleys are where rivers run
//   temperature      cold (-1) to hot (1)
//   humidity         dry (-1) to wet (1)
struct Climate {
    float continentalness = 0.0f;
    float erosion = 0.0f;
    float weirdness = 0.0f;
    float peaksValleys = 0.0f;  // -1 in a valley, 1 on a peak.
    float temperature = 0.0f;
    float humidity = 0.0f;
};

// What decides the density of a column: the surface height before the 3D noise is
// added, and how much of that noise is let in.
struct ColumnShape {
    float height = 0.0f;
    float roughness = 0.0f;  // 0 gives smooth ground, 1 deep overhangs.
    float river = 0.0f;      // 0 to 1: how much of a river valley this column is.
    float rugged = 0.0f;     // 0 to 1, from the erosion.
    float inland = 0.0f;     // 0 at the coast, 1 well inland.
};

// The density is sampled on a grid of 4 blocks and interpolated between the samples,
// so everything that is computed from it (the generator and the lighting passes)
// agrees on the exact surface.
inline constexpr int kDensityCell = 4;
inline constexpr int kTerrainTopY = 255;  // No terrain above this.

class TerrainModel {
   public:
    TerrainModel(std::uint32_t seed, int seaLevel);

    int seaLevel() const noexcept { return sea; }

    // The fields that shape the land, and the two that decide what grows on it.
    void terrainClimate(int x, int z, Climate& climate) const noexcept;
    void biomeClimate(int x, int z, Climate& climate) const noexcept;
    Climate climate(int x, int z) const noexcept;

    ColumnShape shape(int x, int z) const noexcept;
    ColumnShape shape(const Climate& climate, int x, int z) const noexcept;

    // Positive inside the ground.
    float density(const ColumnShape& shape, int x, int y, int z) const noexcept;
    // The highest y above which the column is surely air, given its corners' shapes.
    static int ceilingOf(const ColumnShape& shape) noexcept;

    // Highest solid block of the column, with the caves left out, or WorldMinY - 1.
    int topSolid(int x, int z) const noexcept;

    // Smooth noise used for patches of different surface material and for the caves.
    double patchNoise(int x, int z) const noexcept { return patch.sample(x, z); }
    double rarityNoise(int x, int z) const noexcept { return rarity.sample(x, z); }
    double entranceNoise(int x, int z) const noexcept { return entrance.sample(x, z); }
    // Decides how high the water stands in the caves under a column (see caveWaterLevel in WorldGenerator.cpp).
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
    FractalNoise continentalness;
    FractalNoise erosion;
    FractalNoise weirdness;
    FractalNoise temperature;
    FractalNoise humidity;
    FractalNoise hills;
    FractalNoise detail;
    FractalNoise relief;  // The 3D noise that makes the surface irregular.
    FractalNoise patch;
    FractalNoise rarity;
    FractalNoise entrance;
    FractalNoise aquifer;
    FractalNoise cheese;
    FractalNoise tunnelA;
    FractalNoise tunnelB;
    FractalNoise noodleA;
    FractalNoise noodleB;
};

}  // namespace Engine::Voxel
