#pragma once

#include <array>
#include <stdexcept>

namespace Engine::Render {

// Column-major right-handed orthographic projection for Vulkan clip space.
// Camera-space points in front of the light camera have negative Z. The
// resulting depth range is [0, 1], and the Y row is fully reflected so a
// positive-height Vulkan viewport maps the top of the light-space box to the
// first image row. Both the Y scale AND translation must be reflected: an
// orthographic projection is generally off-center, unlike a perspective one.
using ShadowProjectionMatrix = std::array<float, 16>;

inline ShadowProjectionMatrix makeVulkanShadowOrthoRH_ZO(float left,
                                                         float right,
                                                         float bottom,
                                                         float top,
                                                         float nearDistance,
                                                         float farDistance)
{
    if (!(right > left) || !(top > bottom) || !(nearDistance > 0.0f) || !(farDistance > nearDistance))
        throw std::invalid_argument("Invalid directional-shadow orthographic projection bounds");

    const float invWidth = 1.0f / (right - left);
    const float invHeight = 1.0f / (top - bottom);
    const float invDepth = 1.0f / (farDistance - nearDistance);

    ShadowProjectionMatrix matrix{};

    // X is unchanged.
    matrix[0] = 2.0f * invWidth;
    matrix[12] = -(right + left) * invWidth;

    // Vulkan framebuffer Y points down for a positive-height viewport. Reflect
    // the complete orthographic row, including its off-center translation.
    matrix[5] = -2.0f * invHeight;
    matrix[13] = (top + bottom) * invHeight;

    // RH, zero-to-one depth: view-space -near -> 0 and -far -> 1.
    matrix[10] = -invDepth;
    matrix[14] = -nearDistance * invDepth;
    matrix[15] = 1.0f;

    return matrix;
}

}  // namespace Engine::Render
