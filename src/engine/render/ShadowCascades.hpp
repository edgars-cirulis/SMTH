#pragma once

#include "RenderScene.hpp"

#include <array>
#include <cstdint>
#include <glm/glm.hpp>
#include <span>

namespace Engine::Render {
inline constexpr std::uint32_t kShadowCascadeCount = 4;
inline constexpr float kCascadeBlendFraction = 0.30f;
inline constexpr float kShadowDistance = 128.0f;

struct Aabb {
    glm::vec3 min{ 0.0f };
    glm::vec3 max{ 0.0f };
};

struct ShadowCascades {
    std::array<glm::mat4, kShadowCascadeCount> viewProj{};
    glm::vec4 splits{ 0.0f };
    float depthRange = 1.0f;
};

struct DepthRange {
    float minimum = 0.0f;
    float maximum = 1.0f;
};

constexpr float cascadeBlendStart(float intervalStart, float intervalEnd)
{
    return intervalEnd - (intervalEnd - intervalStart) * kCascadeBlendFraction;
}

DepthRange quantizeDepthRange(float minimum, float maximum);

glm::mat4 makeShadowProjection(float left, float right, float bottom, float top, float nearDistance, float farDistance);

ShadowCascades fitShadowCascades(const CameraView& camera,
                                 const glm::vec3& towardsSun,
                                 std::span<const Aabb> casters,
                                 std::uint32_t resolution);

bool cascadeNeedsCaster(const glm::mat4& cascadeViewProj, const Aabb& box, float margin = 0.01f);
}
