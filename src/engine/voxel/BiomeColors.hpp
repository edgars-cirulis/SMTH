#pragma once

#include "Biomes.hpp"
#include "Terrain.hpp"

#include <array>

namespace Engine::Voxel {
struct BiomeTint {
    std::array<float, 3> vegetation{ 1.0f, 1.0f, 1.0f };
    std::array<float, 3> water{ 1.0f, 1.0f, 1.0f };
};

BiomeTint biomeTint(const Climate& climate, Biome biome) noexcept;

BiomeTint cellTint(const TerrainModel& terrain, int x, int z);

inline constexpr float kTintScale = 2.5f;
}
