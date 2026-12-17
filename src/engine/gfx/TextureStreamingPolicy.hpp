#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

// Which mip of the block atlas has to be resident. All chunks share the atlas,
// so the nearest one decides.
namespace Engine::Gfx {

inline constexpr std::uint32_t kTextureMipLevelCount = 5;
inline constexpr std::uint32_t kInitialResidentMip = 2;
inline constexpr float kTextureMipHysteresis = 8.0f;
// Mip i is wanted below kTextureMipDistances[i] blocks, the last mip beyond.
inline constexpr std::array<float, kTextureMipLevelCount - 1> kTextureMipDistances{ 32.0f, 64.0f, 96.0f, 160.0f };

// Moves at most one level per call, with hysteresis so that the level does not
// bounce while the camera moves around a boundary.
inline std::uint32_t updateTextureMipResidency(std::uint32_t currentMip, float distance) noexcept
{
    currentMip = std::min(currentMip, kTextureMipLevelCount - 1u);
    if (!std::isfinite(distance) || distance < 0.0f)
        return currentMip;

    if (currentMip > 0 && distance < kTextureMipDistances[currentMip - 1] - kTextureMipHysteresis)
        return currentMip - 1u;
    if (currentMip + 1u < kTextureMipLevelCount && distance > kTextureMipDistances[currentMip] + kTextureMipHysteresis)
        return currentMip + 1u;
    return currentMip;
}

}  // namespace Engine::Gfx
