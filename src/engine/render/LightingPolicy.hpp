#pragma once

#include "../voxel/VoxelAoPolicy.hpp"

#include <array>

namespace Engine::Render {

struct LinearRgb {
    float r;
    float g;
    float b;
};

// Hemispherical irradiance in linear scene-referred units. Keep these values
// synchronized with the constants in shaders/mesh.frag. The ground term lifts
// shaded vertical faces; the sky term retains a clear upward-facing gradient.
inline constexpr LinearRgb kGroundIrradiance{ 0.52f, 0.60f, 0.70f };
inline constexpr LinearRgb kSkyIrradiance{ 1.10f, 1.26f, 1.48f };
inline constexpr float kHemisphereBlendPower = 0.90f;
inline constexpr float kFoliageAmbientBoost = 1.22f;
inline constexpr float kFoliageTransmissionStrength = 0.035f;

// AO is a multiplier on indirect diffuse only. It never attenuates direct sun,
// direct shadow visibility, or emissive radiance.
inline constexpr float kVoxelAoMinimumVisibility = Engine::Voxel::kVoxelAoMinimumVisibility;
inline constexpr float kGtaoLightingStrength = 0.24f;
inline constexpr auto kVoxelAoVisibilityLevels = Engine::Voxel::kVoxelAoVisibilityLevels;

constexpr float clamp01(float value) noexcept
{
    return value < 0.0f ? 0.0f : (value > 1.0f ? 1.0f : value);
}

constexpr float hemisphereFactor(float normalY) noexcept
{
    const float h = clamp01(normalY * 0.5f + 0.5f);
    // The testable approximation is intentionally linearized here; the shader
    // applies the same exponent after clamping the geometric hemisphere value.
    return h;
}

constexpr float composeIndirectDiffuseVisibility(float materialOcclusion, float gtaoVisibility, float voxelAoVisibility) noexcept
{
    const float material = (materialOcclusion >= 0.0f && materialOcclusion <= 1.0f) ? materialOcclusion : 1.0f;
    const float gtao = (gtaoVisibility >= 0.0f && gtaoVisibility <= 1.0f) ? gtaoVisibility : 1.0f;
    const float voxel = (voxelAoVisibility >= 0.0f && voxelAoVisibility <= 1.0f)
                            ? (voxelAoVisibility < kVoxelAoMinimumVisibility ? kVoxelAoMinimumVisibility : voxelAoVisibility)
                            : 1.0f;
    const float screen = 1.0f - (1.0f - gtao) * kGtaoLightingStrength;
    return material * screen * voxel;
}

}  // namespace Engine::Render
