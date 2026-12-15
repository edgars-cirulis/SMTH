#pragma once

#include <array>
#include <cstdint>

namespace Engine::Voxel {

// Four calibrated visibility levels used by both the CPU mesher and the
// renderer's indirect-lighting policy. The integer representation is the
// compact value written into each generated mesh vertex.
inline constexpr std::array<std::uint8_t, 4> kVoxelAoQuantizedLevels{ 255, 244, 228, 214 };
inline constexpr std::array<float, 4> kVoxelAoVisibilityLevels{ 1.00f, 0.956f, 0.894f, 0.839f };
inline constexpr float kVoxelAoMinimumVisibility = kVoxelAoVisibilityLevels.back();

constexpr std::uint8_t voxelAoForOcclusion(int occlusion) noexcept
{
    const int level = occlusion < 0 ? 0 : (occlusion > 3 ? 3 : occlusion);
    return kVoxelAoQuantizedLevels[static_cast<std::size_t>(level)];
}

}  // namespace Engine::Voxel
