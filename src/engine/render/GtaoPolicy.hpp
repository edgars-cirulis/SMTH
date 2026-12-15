#pragma once

#include "LightingPolicy.hpp"

namespace Engine::Render {

// Conservative screen-space AO defaults for block-based geometry. GTAO is an
// indirect-light detail term; it must not overpower the directional light or
// become a second source of broad, near-black shadows.
inline constexpr float kGtaoSampleRadiusPixels = 28.0f;
inline constexpr float kGtaoRadiusWorld = 0.85f;
inline constexpr float kGtaoBias = 0.06f;
inline constexpr float kGtaoIntensity = 0.78f;
inline constexpr float kGtaoMinimumRawVisibility = 0.66f;
inline constexpr float kGtaoDepthSigma = 12.0f;
inline constexpr float kDirectShadowStrength = 1.0f;
inline constexpr float kVoxelAmbientStrength = 1.0f;

// Blend raw GTAO visibility toward fully unoccluded lighting. This caps the
// maximum additional ambient darkening at 24%, even if raw GTAO returns zero.
constexpr float applyGtaoLightingStrength(float rawVisibility) noexcept
{
    if (!(rawVisibility >= 0.0f) || !(rawVisibility <= 1.0f))
        return 1.0f;

    return 1.0f - (1.0f - rawVisibility) * kGtaoLightingStrength;
}

// GTAO is deliberately restricted to indirect diffuse illumination. Direct
// sunlight and its shadow visibility are evaluated independently.
constexpr float indirectDiffuseVisibility(float materialOcclusion, float screenAo) noexcept
{
    if (!(materialOcclusion >= 0.0f) || !(materialOcclusion <= 1.0f))
        materialOcclusion = 1.0f;
    return materialOcclusion * applyGtaoLightingStrength(screenAo);
}

}  // namespace Engine::Render
