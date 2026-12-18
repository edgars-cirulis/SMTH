#pragma once

#include "RenderScene.hpp"

#include <array>
#include <cstdint>
#include <glm/glm.hpp>
#include <span>

// CPU side of the cascaded sun shadows.
namespace Engine::Render {

inline constexpr std::uint32_t kShadowCascadeCount = 4;
// Each cascade blends into the next over this last fraction of its interval.
inline constexpr float kCascadeBlendFraction = 0.30f;
// The streamed world is small, so cascades reaching the camera's far plane
// would only waste near-field texels.
inline constexpr float kShadowDistance = 128.0f;

struct Aabb {
    glm::vec3 min{ 0.0f };
    glm::vec3 max{ 0.0f };
};

struct ShadowCascades {
    std::array<glm::mat4, kShadowCascadeCount> viewProj{};
    glm::vec4 splits{ 0.0f };  // Far view depth of each cascade.
    float depthRange = 1.0f;   // Shared by all cascades.
};

struct DepthRange {
    float minimum = 0.0f;
    float maximum = 1.0f;
};

// Where a cascade starts blending into the next, and therefore where the next
// one's coverage has to begin.
constexpr float cascadeBlendStart(float intervalStart, float intervalEnd)
{
    return intervalEnd - (intervalEnd - intervalStart) * kCascadeBlendFraction;
}

// Pads and rounds outwards in coarse steps, so that chunks streaming in and out
// do not keep rescaling shadow depth.
DepthRange quantizeDepthRange(float minimum, float maximum);

// Orthographic projection into Vulkan clip space: y points down, depth is [0, 1].
glm::mat4 makeShadowProjection(float left, float right, float bottom, float top, float nearDistance, float farDistance);

// Fits the cascades to the camera frustum. All of them share one depth mapping,
// so depth bias behaves the same on both sides of a cascade boundary. casters
// are world bounds that may throw shadows into view.
ShadowCascades fitShadowCascades(const CameraView& camera,
                                 const glm::vec3& towardsSun,
                                 std::span<const Aabb> casters,
                                 std::uint32_t resolution);

// Whether geometry in `box` (world bounds) can shadow anything a cascade covers. A
// caster's shadow lands where the cascade's footprint, seen along the sun, meets it,
// so only the box's position across the light matters, not how far it is from the
// sun. `margin` widens the footprint, in fractions of its half width. Conservative:
// it never rejects a box that overlaps the footprint.
bool cascadeNeedsCaster(const glm::mat4& cascadeViewProj, const Aabb& box, float margin = 0.01f);

}  // namespace Engine::Render
