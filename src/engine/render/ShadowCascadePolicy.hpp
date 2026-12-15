#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>

namespace Engine::Render {

inline constexpr float kShadowCascadeBlendFraction = 0.30f;
inline constexpr float kShadowPcfRadiusTexels = 1.0f;

struct ShadowDepthRange {
    float minimum = 0.0f;
    float maximum = 1.0f;
};

// The next cascade's receiver slice starts exactly where the previous
// cascade begins blending to it. Keep this policy shared by all CPU fits.
inline float cascadeBlendStart(float intervalStart, float intervalEnd, float blendFraction)
{
    if (!(intervalEnd > intervalStart))
        throw std::invalid_argument("Invalid shadow cascade interval");

    const float fraction = std::clamp(blendFraction, 0.01f, 0.35f);
    return intervalEnd - (intervalEnd - intervalStart) * fraction;
}

// One texel is the PCF tap spacing for every cascade. Resolution is shared,
// so the weighted 5x5 PCF kernel uses the same texel footprint in every cascade.
inline float shadowPcfTexelStep(uint32_t resolution)
{
    if (resolution == 0)
        throw std::invalid_argument("Invalid shadow-map resolution");
    return kShadowPcfRadiusTexels / static_cast<float>(resolution);
}

// Conservative, outward-rounded light-space depth bounds. All cascades use
// this same interval so depth normalization and world-unit bias do not change
// at cascade transitions.
inline ShadowDepthRange quantizeShadowDepthRange(float minimum, float maximum, float padding, float quantum)
{
    if (!(maximum >= minimum) || !(padding >= 0.0f) || !(quantum > 0.0f))
        throw std::invalid_argument("Invalid shadow depth range");

    return {
        std::floor((minimum - padding) / quantum) * quantum,
        std::ceil((maximum + padding) / quantum) * quantum,
    };
}

}  // namespace Engine::Render
